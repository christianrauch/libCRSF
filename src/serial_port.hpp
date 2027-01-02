#pragma once

#include "crsf/error.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace crsf
{

/// @return the names of all serial ports of the system, whether they are in use
///         or not
std::vector<std::string>
serial_ports();

/// Blocking serial port (8N1, raw, no flow control) based on Asio.
/// Not thread-safe.
class SerialPort
{
public:
    SerialPort(SerialPort &&) noexcept;

    ~SerialPort();

    /// Opens a serial device, e.g. "/dev/ttyUSB0", "/dev/cu.usbserial-10" or
    /// "COM3". Any baud rate the driver supports can be requested, not only the
    /// POSIX standard rates.
    ///
    /// The port is locked while it is open: further attempts to open it fail,
    /// also from other programs, unless they run as root. A program that opened
    /// it earlier without locking is not detected.
    ///
    /// @param device     name of the serial device
    /// @param baud_rate  requested rate in baud
    /// @return the open port, or the system error, e.g.
    ///         std::errc::device_or_resource_busy if the port is locked
    static Result<SerialPort>
    open(const std::string &device, std::uint32_t baud_rate);

    /// Blocks until at least one byte is available.
    ///
    /// @param timeout  longest time to wait; without it, wait indefinitely
    /// @return the received bytes, which are valid until the next call, Errc::timeout if
    ///         none arrived in time, or the system error
    Result<std::span<const std::uint8_t>>
    read_some(std::optional<std::chrono::milliseconds> timeout);

    /// Blocks until all bytes were handed to the driver.
    ///
    /// @param data  bytes to send
    /// @return the system error if that fails
    Result<void>
    write(std::span<const std::uint8_t> data);

    /// @return the rate in baud reported by the driver, which may differ from
    ///         the requested one, or the system error
    Result<std::uint32_t>
    baud_rate() const;

private:
    struct Impl;
    explicit SerialPort(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> impl_;
};

} // namespace crsf
