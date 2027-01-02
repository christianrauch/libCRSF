#pragma once

#include "crsf/error.hpp"
#include "crsf/messages.hpp"
#include "crsf/visibility.hpp"

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace crsf
{

/// Default rate of the full-duplex UART between receiver and flight controller.
/// This is the rate of ExpressLRS. The 416666 baud of the specification are
/// within UART tolerance of it.
inline constexpr std::uint32_t default_baud_rate = 420000;

/// Sends and receives messages over a serial port. Not thread-safe.
class Connection
{
public:
    /// What was received since the port was opened.
    struct Statistics
    {
        std::size_t frames = 0;          ///< Valid frames.
        std::size_t crc_errors = 0;      ///< Possible frames rejected by their CRC.
        std::size_t discarded_bytes = 0; ///< Bytes not part of any valid frame.
    };

    /// Opens a serial device, e.g. "/dev/ttyUSB0", "/dev/cu.usbserial-10" or
    /// "COM3". Any baud rate the driver supports can be requested, not only the
    /// POSIX standard rates. On Linux, this requires glibc 2.42 or newer.
    ///
    /// The port is locked while it is open: further attempts to open it fail,
    /// also from other programs, unless they run as root. A program that opened
    /// it earlier without locking is not detected.
    ///
    /// Without a device, the first serial port of the system on which CRSF
    /// messages arrive is used. The search only listens, for up to 0.6 s per port,
    /// so it does not find devices that are silent, such as a receiver without
    /// a radio link.
    ///
    /// @param device     name of the serial device; if empty, search for it
    /// @param baud_rate  requested rate in baud
    /// @return the open connection, Errc::no_device if the search found no CRSF
    ///         device, or the system error, e.g.
    ///         std::errc::device_or_resource_busy if the port is locked
    CRSF_PUBLIC
    static Result<Connection>
    open(const std::string &device = {}, std::uint32_t baud_rate = default_baud_rate);

    CRSF_PUBLIC
    Connection(Connection &&) noexcept;

    CRSF_PUBLIC
    Connection &
    operator=(Connection &&) noexcept;

    CRSF_PUBLIC
    ~Connection();

    /// Sends one message. Blocks until all bytes were handed to the driver.
    ///
    /// @param message  message to send
    /// @return Errc::invalid_value or Errc::payload_too_large if the message
    ///         cannot be represented, or the system error
    CRSF_PUBLIC
    Result<void>
    send(const Message &message);

    /// Blocks until a message arrives. After protocol errors, such as
    /// Errc::malformed_payload, the offending frame was consumed and receive()
    /// can be called again.
    ///
    /// @param timeout  longest time to wait; without it, wait indefinitely
    /// @return the message, Errc::timeout if none arrived in time, another Errc
    ///         if a frame could not be decoded, or the system error
    CRSF_PUBLIC
    Result<Message>
    receive(std::optional<std::chrono::milliseconds> timeout = std::nullopt);

    /// Blocks until a message of the given type arrives. Other messages are
    /// dropped.
    ///
    /// @tparam T       type of the message, e.g. message::RcChannels; message::Raw stands
    ///                 for all frames without a dedicated message type
    /// @param timeout  longest time to wait, regardless of other messages;
    ///                 without it, wait indefinitely
    /// @return the message, Errc::timeout if none arrived in time, another Errc
    ///         if a frame with the frame type of T (any for message::Raw) could not
    ///         be decoded, or the system error
    template <class T>
    Result<T>
    receive(std::optional<std::chrono::milliseconds> timeout = std::nullopt)
    {
        std::optional<FrameType> type;
        if constexpr (!std::same_as<T, message::Raw>)
        {
            type = T::frame_type;
        }
        return receive_if(
                   type, [](const Message &message) { return std::holds_alternative<T>(message); },
                   timeout)
            .transform([](Message message) { return std::get<T>(std::move(message)); });
    }

    /// @return the name of the serial device
    CRSF_PUBLIC
    const std::string &
    device() const;

    /// @return the rate in baud reported by the driver, which may differ from
    ///         the requested one, or the system error
    CRSF_PUBLIC
    Result<std::uint32_t>
    baud_rate() const;

    /// @return the counters since the port was opened
    CRSF_PUBLIC
    const Statistics &
    statistics() const;

private:
    /// A partial frame is abandoned once the line was silent for this long.
    /// Exceeds the latency of USB serial adapters (typically 16 ms).
    static constexpr std::chrono::milliseconds frame_gap{50};

    /// How long open() listens on each port when it searches for a device.
    static constexpr std::chrono::milliseconds search_time{600};

    struct Impl;

    explicit Connection(std::unique_ptr<Impl> impl);

    /// Listens for CRSF messages. A single message is not enough, because the 8 bit
    /// CRC sometimes matches in other data.
    ///
    /// @return whether messages arrive
    bool
    has_crsf();

    /// Blocks until a wanted message arrives. Other messages are dropped.
    ///
    /// @param type     frame type of the message; without it, any type
    /// @param wanted   whether to return a message with this frame type
    /// @param timeout  longest time to wait; without it, wait indefinitely
    /// @return the message, or an error as documented for receive()
    CRSF_PUBLIC
    Result<Message>
    receive_if(std::optional<FrameType> type, bool (*wanted)(const Message &),
               std::optional<std::chrono::milliseconds> timeout);

    std::unique_ptr<Impl> impl_;
};

} // namespace crsf
