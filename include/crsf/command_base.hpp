#pragma once

#include <cstdint>

namespace crsf::command
{

/// Base of all commands in commands.hpp, except for Ack and Raw.
///
/// @tparam Command     number of the command group
/// @tparam Subcommand  number of the command within the group
template <std::uint8_t Command, std::uint8_t Subcommand>
struct CommandBase
{
    static constexpr std::uint8_t command_id = Command;
    static constexpr std::uint8_t subcommand_id = Subcommand;
};

} // namespace crsf::command
