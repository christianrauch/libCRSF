#pragma once

#include "crsf/address.hpp"
#include "crsf/connection.hpp"
#include "crsf/error.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace crsf
{

inline constexpr std::size_t max_frame_size = 64;
inline constexpr std::size_t max_payload = 60;          ///< Short header.
inline constexpr std::size_t max_extended_payload = 58; ///< Extended header.

/// @param type  type of a frame
/// @return whether such frames carry destination and origin addresses
constexpr bool
is_extended(FrameType type)
{
    switch (type)
    {
    // Exceptions to the "0x28 and higher is extended" rule. The specification
    // is silent about 0xAC, which is treated like 0xAA.
    case FrameType::Logging:
    case FrameType::ArduPilot:
    case FrameType::MlrsToModule:
    case FrameType::MlrsToRemote:
    case FrameType::MavlinkEnvelope:
    case FrameType::MavlinkSysStatus:
        return false;
    default:
        return static_cast<std::uint8_t>(type) >= 0x28;
    }
}

/// One CRSF frame with its checksum and length removed.
struct Frame
{
    Address sync; ///< First byte, 0xC8 for most frames.
    FrameType type;
    std::optional<Route> route; ///< Present in received frames if is_extended(type).
    std::vector<std::uint8_t> payload;
};

/// Constructs the wire representation, including sync byte, length and CRC.
///
/// @param frame  frame to convert
/// @return the bytes, or Errc::payload_too_large
Result<std::vector<std::uint8_t>>
build_frame(const Frame &frame);

/// Incremental parser. Accepts arbitrarily fragmented input and
/// resynchronises after noise or corrupted frames. Performs no I/O.
///
/// Frames may start with the sync byte 0xC8 or with any known device address.
class FrameParser
{
public:
    /// Adds received bytes to the buffer.
    ///
    /// @param data  any number of bytes
    void
    feed(std::span<const std::uint8_t> data);

    /// Removes the next complete frame from the buffer.
    ///
    /// @return the frame, or nullopt if more input is needed
    std::optional<Frame>
    next();

    /// Discards the first pending byte. Gives up on a partially received frame,
    /// e.g. after the line went idle: the bytes behind are searched again.
    void
    discard_byte();

    /// @return the number of buffered bytes that are not yet part of a returned frame
    std::size_t
    pending() const
    {
        return buffer_.size() - position_;
    }

    /// @return the counters since the parser was created
    const Connection::Statistics &
    statistics() const
    {
        return statistics_;
    }

private:
    std::vector<std::uint8_t> buffer_;
    std::size_t position_ = 0;
    Connection::Statistics statistics_;
};

} // namespace crsf
