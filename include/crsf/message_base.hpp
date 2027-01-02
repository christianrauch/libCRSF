#pragma once

#include "crsf/address.hpp"

#include <cstdint>

namespace crsf { enum class FrameType : std::uint8_t; }

namespace crsf::message
{

/// Base of the messages without addresses, such as telemetry.
///
/// @tparam Type  type of the frame that carries the message
template <FrameType Type>
struct BroadcastMessageBase
{
    static constexpr FrameType frame_type = Type;
};

/// Base of the messages from one device to another, such as commands.
///
/// @tparam Type  type of the frame that carries the message
template <FrameType Type>
struct RoutedMessageBase
{
    static constexpr FrameType frame_type = Type;
    Route route; ///< By default from the flight controller to all devices.
};

} // namespace crsf::message
