#pragma once

#include "crsf/crsf.hpp"

#include <vector>

/// At least one instance of every message and command type, with distinct
/// values so that swapped or truncated fields are detected. All routed messages
/// use the same route, which is not the default.
namespace samples
{

using namespace crsf;

std::vector<command::Command>
commands();

std::vector<Message>
messages();

} // namespace samples
