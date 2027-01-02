#pragma once

#include "crsf/error.hpp"
#include "crsf/messages.hpp"
#include "frame.hpp"

namespace crsf
{

/// Converts a message to a frame.
///
/// @param message  message to convert
/// @return the frame, or Errc::invalid_value if a field cannot be represented, or if
///         the route of a message::Raw is not allowed
Result<Frame>
serialise(const Message &message);

/// Converts a frame to a message. Additional trailing bytes, as sent by newer
/// protocol versions, are ignored.
///
/// @param frame  frame to convert
/// @return the message, which is a message::Raw for unknown types, or
///         Errc::malformed_payload or Errc::command_crc_mismatch
Result<Message>
deserialise(const Frame &frame);

} // namespace crsf
