#pragma once

#include "crsf/parameter_base.hpp"
#include "crsf/visibility.hpp"

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/// Device parameters: the content of (reassembled) ParameterEntry messages.
///
/// Parameters are sorted by the code of their type, which starts their comment.
namespace crsf
{

/// Type of a parameter, which determines its layout.
enum class ParameterType : std::uint8_t
{
    Uint8 = 0x00,
    Int8 = 0x01,
    Uint16 = 0x02,
    Int16 = 0x03,
    Uint32 = 0x04,
    Int32 = 0x05,
    Float = 0x08,
    TextSelection = 0x09,
    String = 0x0A,
    Folder = 0x0B,
    Info = 0x0C,
    Command = 0x0D,
    OutOfRange = 0x7F,
};

namespace parameter
{

/// Integer types. The specification deprecates them and does not state their
/// layout, but ExpressLRS uses them, e.g. for the channel of the VTX.
///
/// @tparam T     type of the value
/// @tparam Type  parameter type that belongs to T
template <class T, ParameterType Type>
struct Integer : ParameterBase<Type>
{
    T value = 0, min = 0, max = 0, default_value = 0;
    std::string unit;
};

using Uint8 = Integer<std::uint8_t, ParameterType::Uint8>;    ///< 0x00
using Int8 = Integer<std::int8_t, ParameterType::Int8>;       ///< 0x01
using Uint16 = Integer<std::uint16_t, ParameterType::Uint16>; ///< 0x02
using Int16 = Integer<std::int16_t, ParameterType::Int16>;    ///< 0x03
using Uint32 = Integer<std::uint32_t, ParameterType::Uint32>; ///< 0x04
using Int32 = Integer<std::int32_t, ParameterType::Int32>;    ///< 0x05

/// 0x08
struct Float : ParameterBase<ParameterType::Float>
{
    double value = 0, min = 0, max = 0, default_value = 0;
    std::uint8_t decimal_point = 0; ///< Decimal places, to which a written value is rounded
    double step_size = 0;           ///< Recommended change of the value
    std::string unit;
};

/// 0x09
struct TextSelection : ParameterBase<ParameterType::TextSelection>
{
    std::string options;                                         ///< Semicolon-separated
    std::uint8_t value = 0, min = 0, max = 0, default_value = 0; ///< Index into options
    std::string unit;

    /// @return the texts of all options; they refer to `options`
    CRSF_PUBLIC
    std::vector<std::string_view>
    option_list() const;

    /// @return the text of the current option, which refers to `options`; empty
    ///         if the value is out of range
    CRSF_PUBLIC
    std::string_view
    selected() const;

    /// Changes the value to an option, for example before ParameterClient::write().
    /// The index of an option can depend on the device.
    ///
    /// @param option  text of the option
    /// @return whether there is such an option; otherwise the value is unchanged.
    ///         Options without a text are not available and cannot be selected.
    CRSF_PUBLIC
    bool
    select(std::string_view option);
};

/// 0x0A
struct String : ParameterBase<ParameterType::String>
{
    std::string value;
    std::uint8_t max_length = 0;
};

/// 0x0B
struct Folder : ParameterBase<ParameterType::Folder>
{
    std::vector<std::uint8_t> children; ///< Parameter numbers
};

/// 0x0C
struct Info : ParameterBase<ParameterType::Info>
{
    std::string info;
};

/// State of a command parameter, or what the host requests of it.
enum class CommandStatus : std::uint8_t
{
    Ready = 0,              ///< Sent by the device
    Start = 1,              ///< Sent by the host
    Progress = 2,           ///< Sent by the device
    ConfirmationNeeded = 3, ///< Sent by the device
    Confirm = 4,            ///< Sent by the host
    Cancel = 5,             ///< Sent by the host
    Poll = 6,               ///< Sent by the host
};

/// 0x0D
struct Command : ParameterBase<ParameterType::Command>
{
    CommandStatus status = CommandStatus::Ready;
    /// Time after which the host should poll the status, up to 25.5 s in steps of 0.1 s.
    /// ExpressLRS sends another unit: a tenth of this value is meant.
    std::chrono::milliseconds timeout{0};
    std::string info;
};

/// 0x7F: Marks the end of the parameter list.
struct OutOfRange : ParameterBase<ParameterType::OutOfRange>
{
};

/// Parameter of a type this library does not know.
struct Unknown
{
    std::uint8_t type = 0; ///< Without the hidden bit
    std::vector<std::uint8_t> data;
};

} // namespace parameter

/// Any parameter type together with its value, limits, etc.
using ParameterValue =
    std::variant<parameter::Unknown, parameter::Uint8, parameter::Int8, parameter::Uint16,
                 parameter::Int16, parameter::Uint32, parameter::Int32, parameter::Float,
                 parameter::TextSelection, parameter::String, parameter::Folder, parameter::Info,
                 parameter::Command, parameter::OutOfRange>;

/// One entry in the menu of a device.
struct Parameter
{
    std::uint8_t parent = 0; ///< Number of the parent folder; 0 is the root.
    bool hidden = false;
    std::string name;
    ParameterValue value;
};

} // namespace crsf
