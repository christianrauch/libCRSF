#pragma once

#include "crsf/crsf.hpp"

#include <charconv>
#include <cstring>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>

/// Converts a complete text to a number.
///
/// @param text   text to convert
/// @param value  where to store the number
/// @return whether the text is a number in the range of the type
template <class T>
bool
parse_number(const char *text, T &value)
{
    const char *end = text + std::strlen(text);
    const std::from_chars_result result = std::from_chars(text, end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

/// Opens a serial port and prints the reason if that fails.
///
/// @param device     name of the serial device; if empty, the first serial port with
///                   a CRSF device is used
/// @param baud_rate  requested rate in baud
/// @return the open connection, or nullopt if that failed
inline std::optional<crsf::Connection>
connect(const std::string &device, std::uint32_t baud_rate)
{
    crsf::Result<crsf::Connection> connection = crsf::Connection::open(device, baud_rate);
    if (!connection)
    {
        std::cerr << (device.empty() ? "error" : device) << ": " << connection.error().message()
                  << std::endl;
        return std::nullopt;
    }
    if (device.empty())
    {
        std::cerr << "Using " << connection->device() << std::endl;
    }
    return std::move(*connection);
}
