#pragma once

#include "crsf/error.hpp"
#include "crsf/messages.hpp"
#include "frame.hpp"

#include <cstdint>
#include <vector>

namespace crsf
{

/// Encodes a command including its inner CRC.
///
/// @param command  command to encode; the CRC also covers its route
/// @return the payload of the frame, or Errc::invalid_value if a field cannot be
///         represented
Result<std::vector<std::uint8_t>>
encode_command(const message::Command &command);

/// Decodes a command and checks its inner CRC.
///
/// @param frame  frame of type FrameType::Command with a route, which the CRC covers
/// @return the command, Errc::malformed_payload or Errc::command_crc_mismatch
Result<message::Command>
decode_command(const Frame &frame);

} // namespace crsf
