#pragma once

#include "crsf/error.hpp"
#include "crsf/parameters.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace crsf
{

/// Decodes a complete entry.
///
/// @param data  content of all chunks
/// @return the parameter, or Errc::malformed_payload
Result<Parameter>
decode_parameter(std::span<const std::uint8_t> data);

/// Encodes a complete entry.
///
/// @param parameter  parameter to encode
/// @return the content of all chunks, or Errc::invalid_value if a field cannot be
///         represented
Result<std::vector<std::uint8_t>>
encode_parameter(const Parameter &parameter);

/// Encodes only the current value, as carried by message::ParameterWrite.
///
/// @param value  parameter with the value, for parameter::Float also with the
///               number of decimal places
/// @return the bytes, or Errc::invalid_value for types that cannot be written
Result<std::vector<std::uint8_t>>
encode_value(const ParameterValue &value);

/// Decodes a value, as carried by message::ParameterWrite. Does not check its limits.
///
/// @param parameter  parameter that the value belongs to, which determines the layout
/// @param data       encoded value
/// @return the parameter with the new value, Errc::invalid_value for types that cannot
///         be written, or Errc::malformed_payload
Result<ParameterValue>
decode_value(ParameterValue parameter, std::span<const std::uint8_t> data);

} // namespace crsf
