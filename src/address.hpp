#pragma once

#include "crsf/address.hpp"

namespace crsf
{

/// @param address  value of an address
/// @return whether the specification assigns it to a device
bool
is_known(Address address);

} // namespace crsf
