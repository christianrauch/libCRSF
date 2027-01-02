#include "serial_port.hpp"

#include <asio.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#ifndef _WIN32
#include <sys/ioctl.h>
#include <termios.h>

#include <cerrno>
#endif
#ifdef __APPLE__
#include <IOKit/serial/ioss.h>
#endif

namespace crsf
{
namespace
{

/// Asio reports system errors in a category of its own, which does not compare
/// equal to std::errc values. Converts them to the standard category.
///
/// @param ec  error reported by Asio
/// @return the error in the standard category
std::unexpected<std::error_code>
io_error(const std::error_code &ec)
{
    if (ec.category() == asio::error::get_system_category())
    {
        return std::unexpected(std::error_code(ec.value(), std::system_category()));
    }
    return std::unexpected(ec);
}

#ifndef _WIN32
/// @return the error of the last system call
std::unexpected<std::error_code>
last_error()
{
    return std::unexpected(std::error_code(errno, std::system_category()));
}
#endif

} // namespace

std::vector<std::string>
serial_ports()
{
    std::vector<std::string> ports;
#ifdef _WIN32
    for (int number = 1; number <= 256; ++number)
    {
        const std::string name = "COM" + std::to_string(number);
        std::array<char, 1024> target;
        if (::QueryDosDeviceA(name.c_str(), target.data(), static_cast<DWORD>(target.size())) != 0)
        {
            ports.push_back(name);
        }
    }
#else
#ifdef __APPLE__
    const std::filesystem::path directory = "/dev";
#else
    const std::filesystem::path directory = "/sys/class/tty";
#endif
    std::error_code ec;
    for (const std::filesystem::directory_entry &entry :
         std::filesystem::directory_iterator(directory, ec))
    {
        const std::string name = entry.path().filename().string();
#ifdef __APPLE__
        if (!name.starts_with("cu."))
        {
            continue;
        }
#else
        // Virtual consoles have no device. Type 0 is a port without hardware.
        if (!std::filesystem::exists(entry.path() / "device", ec))
        {
            continue;
        }
        std::ifstream type_file(entry.path() / "type");
        if (int type = 0; type_file >> type && type == 0)
        {
            continue;
        }
#endif
        ports.push_back("/dev/" + name);
    }
    std::ranges::sort(ports);
#endif
    return ports;
}

struct SerialPort::Impl
{
    std::array<std::uint8_t, 256> buffer{}; ///< Must outlive the context, which may use it
    bool reading = false;                   ///< Whether a read has not finished yet
    std::error_code result;                 ///< Of the last finished read
    std::size_t count = 0;                  ///< Bytes of the last finished read

    asio::io_context context;
    asio::serial_port port{context};
};

SerialPort::SerialPort(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

SerialPort::SerialPort(SerialPort &&) noexcept = default;

SerialPort::~SerialPort() = default;

Result<SerialPort>
SerialPort::open(const std::string &device, std::uint32_t baud_rate)
{
    if (baud_rate == 0) // would hang up the line
    {
        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
    }

    std::unique_ptr<Impl> impl = std::make_unique<Impl>();
    asio::serial_port &port = impl->port;
    std::error_code ec;

    port.open(device, ec);
#ifndef _WIN32
    // Two programs reading the same port would each get only a part of the
    // data. Windows always opens ports exclusively.
    if (!ec && ::ioctl(port.native_handle(), TIOCEXCL) < 0)
    {
        ec.assign(errno, std::system_category());
    }
#endif
    if (!ec)
    {
        port.set_option(asio::serial_port_base::character_size(8), ec);
    }
    if (!ec)
    {
        port.set_option(asio::serial_port_base::parity(asio::serial_port_base::parity::none), ec);
    }
    if (!ec)
    {
        port.set_option(asio::serial_port_base::stop_bits(asio::serial_port_base::stop_bits::one),
                        ec);
    }
    if (!ec)
    {
        port.set_option(
            asio::serial_port_base::flow_control(asio::serial_port_base::flow_control::none), ec);
    }
#ifdef _WIN32
    if (!ec)
    {
        port.set_option(asio::serial_port_base::baud_rate(baud_rate), ec);
    }
#endif
    if (ec)
    {
        return io_error(ec);
    }

#ifndef _WIN32
    // Asio only accepts the standard baud rates here. This comes last, because
    // the Asio options above rewrite the terminal settings.
    const int fd = port.native_handle();
#ifdef __APPLE__
    speed_t speed = baud_rate;
    if (::ioctl(fd, IOSSIOSPEED, &speed) == 0)
    {
        return SerialPort(std::move(impl));
    }
    if (errno != ENOTTY) // Pseudo terminals do not support this request.
    {
        return last_error();
    }
#endif
    termios settings{};
    if (::tcgetattr(fd, &settings) < 0 || ::cfsetspeed(&settings, baud_rate) < 0 ||
        ::tcsetattr(fd, TCSANOW, &settings) < 0)
    {
        return last_error();
    }
#endif
    return SerialPort(std::move(impl));
}

Result<std::span<const std::uint8_t>>
SerialPort::read_some(std::optional<std::chrono::milliseconds> timeout)
{
    // Asio's blocking reads have no timeout, so this runs an asynchronous read. It
    // continues after a timeout, because cancelling it can lose data on Windows.
    Impl &impl = *impl_;
    if (!impl.reading)
    {
        impl.reading = true;
        impl.port.async_read_some(asio::buffer(impl.buffer),
                                  [&impl](const std::error_code &ec, std::size_t size)
                                  {
                                      impl.reading = false;
                                      impl.result = ec;
                                      impl.count = size;
                                  });
    }
    impl.context.restart();
    if (timeout)
    {
        impl.context.run_for(*timeout);
        impl.context.poll(); // also if the timeout is 0
    }
    else
    {
        impl.context.run();
    }

    if (impl.reading)
    {
        return std::unexpected(Errc::timeout);
    }
    if (impl.result)
    {
        return io_error(impl.result);
    }
    return std::span(impl.buffer).first(impl.count);
}

Result<void>
SerialPort::write(std::span<const std::uint8_t> data)
{
    std::error_code ec;
    asio::write(impl_->port, asio::buffer(data.data(), data.size()), ec);
    if (ec)
    {
        return io_error(ec);
    }
    return {};
}

Result<std::uint32_t>
SerialPort::baud_rate() const
{
#ifdef _WIN32
    asio::serial_port_base::baud_rate rate;
    std::error_code ec;
    impl_->port.get_option(rate, ec);
    if (ec)
    {
        return io_error(ec);
    }
    return rate.value();
#else
    termios settings{};
    if (::tcgetattr(impl_->port.native_handle(), &settings) < 0)
    {
        return last_error();
    }
    return static_cast<std::uint32_t>(::cfgetospeed(&settings));
#endif
}

} // namespace crsf
