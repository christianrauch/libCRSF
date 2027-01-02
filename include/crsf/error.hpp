#pragma once

#include "crsf/visibility.hpp"

#include <expected>
#include <system_error>

namespace crsf
{

/// Protocol-level errors. I/O errors have other categories, e.g. the system category.
enum class Errc
{
    timeout = 1,          ///< No (complete) data arrived in time.
    payload_too_large,    ///< The payload does not fit into one CRSF frame.
    invalid_value,        ///< A field cannot be represented, or a parameter has the wrong type.
    malformed_payload,    ///< The payload is too short or inconsistent.
    command_crc_mismatch, ///< The inner CRC of a direct command (0x32) is wrong.
    value_rejected,       ///< The device did not accept a written parameter value.
    out_of_range,         ///< The device reports that the parameter does not exist.
    no_device,            ///< No serial port has a CRSF device.
    cancelled,            ///< A command was cancelled, as it was not confirmed.
};

/// @return the category of all Errc values
CRSF_PUBLIC
const std::error_category &
error_category() noexcept;

/// Converts an Errc value to std::error_code.
///
/// @param e  value to convert
/// @return the error code in error_category()
inline std::error_code
make_error_code(Errc e) noexcept
{
    return {static_cast<int>(e), error_category()};
}

/// Return type of all functions that can fail.
///
/// @tparam T  type of the value in case of success
template <class T>
using Result = std::expected<T, std::error_code>;

} // namespace crsf

/// Lets Errc values convert to std::error_code implicitly.
template <>
struct std::is_error_code_enum<crsf::Errc> : std::true_type
{
};
