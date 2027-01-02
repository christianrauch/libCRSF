#pragma once

#include <cstdint>

namespace crsf { enum class ParameterType : std::uint8_t; }

namespace crsf::parameter
{

/// Base of all parameters in parameters.hpp, except for Unknown.
///
/// @tparam Type  type of the parameter
template <ParameterType Type>
struct ParameterBase
{
    static constexpr ParameterType type = Type;
};

} // namespace crsf::parameter
