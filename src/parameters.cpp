#include "parameters.hpp"

#include "codec_helpers.hpp"
#include "reader.hpp"
#include "writer.hpp"

#include <algorithm>
#include <cmath>
#include <ranges>

namespace crsf
{
namespace
{

template <class Ar, class T>
    requires(
        requires(T &p) { p.min; } && !requires(T &p) { p.decimal_point; })
void
codec(Ar &ar, T &p)
{
    if constexpr (requires { p.options; })
    {
        ar.string(p.options);
    }
    ar(p.value, p.min, p.max, p.default_value);
    ar.tail_string(p.unit);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, parameter::Float> p)
{
    const auto values = [&ar, &p](double factor)
    {
        scaled<std::int32_t>(ar, p.value, factor);
        scaled<std::int32_t>(ar, p.min, factor);
        scaled<std::int32_t>(ar, p.max, factor);
        scaled<std::int32_t>(ar, p.default_value, factor);
        ar(p.decimal_point);
        scaled<std::int32_t>(ar, p.step_size, factor);
    };
    if constexpr (Ar::reading)
    {
        // The number of decimal places follows the values that depend on it.
        values(1);
        const double factor = std::pow(10.0, p.decimal_point);
        for (double *value : {&p.value, &p.min, &p.max, &p.default_value, &p.step_size})
        {
            *value /= factor;
        }
    }
    else
    {
        values(std::pow(10.0, p.decimal_point));
    }
    ar.tail_string(p.unit);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, parameter::String> p)
{
    ar.string(p.value);
    ar(p.max_length);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, parameter::Folder> p)
{
    constexpr std::uint8_t end = 0xFF;
    if constexpr (!Ar::reading)
    {
        ar.check(!std::ranges::contains(p.children, end));
    }
    ar.rest(p.children);
    if constexpr (Ar::reading)
    {
        p.children.erase(std::ranges::find(p.children, end), p.children.end());
    }
    else
    {
        ar.tag(end);
    }
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, parameter::Info> p)
{
    ar.tail_string(p.info);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, parameter::Command> p)
{
    constexpr int unit = 100; // ms
    std::uint8_t timeout = 0;
    if constexpr (!Ar::reading)
    {
        ar.check(p.timeout.count() >= 0 && p.timeout.count() <= 255 * unit);
        timeout = static_cast<std::uint8_t>(p.timeout.count() / unit);
    }
    ar(p.status, timeout);
    if constexpr (Ar::reading)
    {
        p.timeout = std::chrono::milliseconds(unit * timeout);
    }
    ar.tail_string(p.info);
}

template <class Ar>
void
codec(Ar &, Ref<Ar, parameter::OutOfRange>)
{
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, parameter::Unknown> p)
{
    ar.rest(p.data);
}

/// Reads or writes only the current value, as carried by message::ParameterWrite.
///
/// @param ar  Reader or Writer
/// @param p   parameter with the value
/// @return whether parameters of this type have a value
template <class Ar, class T>
bool
value_codec(Ar &ar, T &p)
{
    bool has_value = true;
    if constexpr (requires { p.max_length; })
    {
        ar.string(p.value);
    }
    else if constexpr (requires { p.decimal_point; })
    {
        scaled<std::int32_t>(ar, p.value, std::pow(10.0, p.decimal_point));
    }
    else if constexpr (requires { p.value; })
    {
        ar(p.value);
    }
    else if constexpr (requires { p.status; })
    {
        ar(p.status);
    }
    else
    {
        has_value = false;
    }
    return has_value;
}

constexpr std::uint8_t hidden_bit = 0x80;

/// Decodes the part of a parameter that depends on its type.
///
/// @param type   type of the parameter without the hidden bit
/// @param ar     data following the name
/// @param value  where to store the parameter
void
decode_as(std::uint8_t type, Reader &ar, ParameterValue &value)
{
    const auto try_type = [&]<class T>()
    {
        if constexpr (!std::same_as<T, parameter::Unknown>)
        {
            if (static_cast<std::uint8_t>(T::type) != type)
            {
                return false;
            }
            codec(ar, value.emplace<T>());
            return true;
        }
        return false;
    };
    if (!find_type<ParameterValue>(try_type))
    {
        codec(ar, value.emplace<parameter::Unknown>(type));
    }
}

} // namespace

std::vector<std::string_view>
parameter::TextSelection::option_list() const
{
    std::vector<std::string_view> result;
    for (const std::ranges::subrange<std::string_view::iterator> part :
         std::views::split(std::string_view(options), ';'))
    {
        result.emplace_back(part.begin(), part.end());
    }
    return result;
}

std::string_view
parameter::TextSelection::selected() const
{
    const std::vector<std::string_view> list = option_list();
    return value < list.size() ? list[value] : std::string_view{};
}

bool
parameter::TextSelection::select(std::string_view option)
{
    const std::vector<std::string_view> list = option_list();
    const std::ptrdiff_t index = std::ranges::find(list, option) - list.begin();
    if (option.empty() || index == std::ssize(list))
    {
        return false;
    }
    value = static_cast<std::uint8_t>(index);
    return true;
}

Result<Parameter>
decode_parameter(std::span<const std::uint8_t> data)
{
    Reader ar(data);
    Parameter parameter;
    std::uint8_t type = 0;
    ar(parameter.parent, type);
    ar.tail_string(parameter.name); // may be missing for OutOfRange
    parameter.hidden = type & hidden_bit;
    decode_as(type & ~hidden_bit & 0xFF, ar, parameter.value);
    if (!ar.ok())
    {
        return std::unexpected(Errc::malformed_payload);
    }
    return parameter;
}

Result<std::vector<std::uint8_t>>
encode_parameter(const Parameter &parameter)
{
    Writer ar;
    ar(parameter.parent);
    std::visit(
        [&]<class T>(const T &p)
        {
            std::uint8_t type = 0;
            if constexpr (std::same_as<T, parameter::Unknown>)
            {
                type = p.type;
            }
            else
            {
                type = static_cast<std::uint8_t>(T::type);
            }
            ar.tag(static_cast<std::uint8_t>(type | (parameter.hidden ? hidden_bit : 0)));
            ar.string(parameter.name);
            codec(ar, p);
        },
        parameter.value);
    if (!ar.ok())
    {
        return std::unexpected(Errc::invalid_value);
    }
    return ar.take();
}

Result<std::vector<std::uint8_t>>
encode_value(const ParameterValue &value)
{
    Writer ar;
    const bool writable = std::visit([&ar](const auto &p) { return value_codec(ar, p); }, value);
    if (!writable || !ar.ok())
    {
        return std::unexpected(Errc::invalid_value);
    }
    return ar.take();
}

Result<ParameterValue>
decode_value(ParameterValue parameter, std::span<const std::uint8_t> data)
{
    Reader ar(data);
    if (!std::visit([&ar](auto &p) { return value_codec(ar, p); }, parameter))
    {
        return std::unexpected(Errc::invalid_value);
    }
    if (!ar.ok())
    {
        return std::unexpected(Errc::malformed_payload);
    }
    return parameter;
}

} // namespace crsf
