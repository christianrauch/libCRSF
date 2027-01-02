#pragma once

#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>
#include <variant>

/// Reader and Writer share one interface, so that each message layout is
/// described once, by a `codec` function template, for both directions.
/// Integers are big endian. Errors are sticky and checked once at the end.
namespace crsf
{

/// Types that are transmitted as an integer.
template <class T>
concept Scalar = std::integral<T> || std::is_enum_v<T>;

/// Type of the value passed to codec functions: `T&` for reading, `const T&` for
/// writing.
///
/// @tparam Archive  Reader or Writer
/// @tparam T        type of the value
template <class Archive, class T>
using Ref = std::conditional_t<Archive::reading, T &, const T &>;

/// Rounds a value and limits it to the range of an integer type.
///
/// @tparam T     integer type that is transmitted
/// @param value  value to convert
/// @return the nearest value that T can represent; 0 for NaN
template <class T>
T
to_raw(double value)
{
    if (std::isnan(value))
    {
        return 0;
    }
    const double rounded = std::round(value);
    if (rounded <= static_cast<double>(std::numeric_limits<T>::min()))
    {
        return std::numeric_limits<T>::min();
    }
    if (rounded >= static_cast<double>(std::numeric_limits<T>::max()))
    {
        return std::numeric_limits<T>::max();
    }
    return static_cast<T>(rounded);
}

/// Reads or writes a value that is transmitted as the integer value * factor + offset.
///
/// @tparam T      integer type that is transmitted
/// @param ar      Reader or Writer
/// @param value   value in the unit of the message
/// @param factor  number of transmitted steps per unit
/// @param offset  transmitted integer for the value 0
template <class T, class Ar>
void
scaled(Ar &ar, Ref<Ar, double> value, double factor, double offset = 0)
{
    T raw = 0;
    if constexpr (!Ar::reading)
    {
        raw = to_raw<T>(value * factor + offset);
    }
    ar(raw);
    if constexpr (Ar::reading)
    {
        value = (raw - offset) / factor;
    }
}

/// Calls a function for each type of a variant, until it returns true.
///
/// @tparam Variant  variant with the types
/// @param f         function with the type as template argument
/// @return whether the function returned true for one of the types
template <class Variant, class F>
bool
find_type(F &&f)
{
    return [&f]<std::size_t... I>(std::index_sequence<I...>)
    {
        return (f.template operator()<std::variant_alternative_t<I, Variant>>() || ...);
    }(std::make_index_sequence<std::variant_size_v<Variant>>());
}

/// Reads or writes the pit mode bit field shared by VTX telemetry and commands.
///
/// @param ar  Reader or Writer
/// @param m   message or command with the fields
template <class Archive, class T>
void
pit_mode(Archive &ar, T &m)
{
    std::uint8_t bits = 0;
    if constexpr (!Archive::reading)
    {
        ar.check(m.pitmode_control < 4 && m.pitmode_switch < 16);
        bits = static_cast<std::uint8_t>((m.pit_mode ? 1 : 0) | m.pitmode_control << 1 |
                                         m.pitmode_switch << 3);
    }
    ar(bits);
    if constexpr (Archive::reading)
    {
        m.pit_mode = bits & 1;
        m.pitmode_control = bits >> 1 & 0x03;
        m.pitmode_switch = bits >> 3 & 0x0F;
    }
}

} // namespace crsf
