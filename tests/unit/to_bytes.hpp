#pragma once

#include "frame.hpp"
#include "messages.hpp"

#include <cstdint>
#include <vector>

/// @param message  message to convert
/// @return what a Connection transmits for the message
inline std::vector<std::uint8_t>
to_bytes(const crsf::Message &message)
{
    return crsf::build_frame(crsf::serialise(message).value()).value();
}
