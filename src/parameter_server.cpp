#include "crsf/parameter_server.hpp"

#include "frame.hpp"
#include "parameters.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace crsf
{

namespace
{

/// Content of a chunk, which follows the number of the parameter and of the chunks.
constexpr std::size_t chunk_size = max_extended_payload - 2;

/// @param value  parameter with a new value
/// @return whether the value is within the limits of the parameter
bool
is_allowed(const ParameterValue &value)
{
    return std::visit(
        [](const auto &p)
        {
            if constexpr (requires { p.max_length; })
            {
                return p.value.size() <= p.max_length;
            }
            else if constexpr (requires { p.options; })
            {
                return p.value >= p.min && p.value <= p.max && !p.selected().empty();
            }
            else if constexpr (requires { p.min; })
            {
                return p.value >= p.min && p.value <= p.max;
            }
            else
            {
                return true;
            }
        },
        value);
}

/// @param request  what the host requests
/// @param status   current status of the command
/// @return whether the request makes sense in this state. Others, such as a repeated
///         confirmation, must not run the command again.
bool
is_expected(parameter::CommandStatus request, parameter::CommandStatus status)
{
    using enum parameter::CommandStatus;
    switch (request)
    {
    case Start:
        return status != Progress;
    case Confirm:
        return status == ConfirmationNeeded;
    case Cancel:
    case Poll:
        return status != Ready;
    default:
        return false;
    }
}

} // namespace

Result<bool>
ParameterServer::handle(const Message &message)
{
    const Address address = info_.route.origin;
    const auto handled = [] { return true; };
    if (const message::ParameterPing *ping = std::get_if<message::ParameterPing>(&message))
    {
        if (ping->route.destination != address && ping->route.destination != Address::Broadcast)
        {
            return false;
        }
        info_.route.destination = ping->route.origin;
        info_.parameters_total = parameters_.empty() ? 0 : parameters_.rbegin()->first;
        return connection_.send(info_).transform(handled);
    }
    if (const message::ParameterRead *read = std::get_if<message::ParameterRead>(&message))
    {
        if (read->route.destination != address)
        {
            return false;
        }
        return send_entry(read->route.origin, read->number, read->chunk).transform(handled);
    }
    if (const message::ParameterWrite *request = std::get_if<message::ParameterWrite>(&message))
    {
        if (request->route.destination != address)
        {
            return false;
        }
        return write(*request);
    }
    return false;
}

Result<void>
ParameterServer::send_entry(Address host, std::uint8_t number, std::uint8_t chunk)
{
    Parameter parameter{0, false, "", parameter::OutOfRange{}};
    if (const std::map<std::uint8_t, Parameter>::const_iterator found = parameters_.find(number);
        found != parameters_.end())
    {
        parameter = found->second;
    }
    else if (number == 0)
    {
        parameter = {0, false, info_.name, parameter::Folder{}};
    }

    if (parameter::Folder *folder = std::get_if<parameter::Folder>(&parameter.value))
    {
        folder->children.clear();
        for (const auto &[child, content] : parameters_)
        {
            if (child != 0 && content.parent == number)
            {
                folder->children.push_back(child);
            }
        }
    }

    const Result<std::vector<std::uint8_t>> data = encode_parameter(parameter);
    if (!data)
    {
        return std::unexpected(data.error());
    }
    const std::size_t last_chunk = (data->size() - 1) / chunk_size;
    if (last_chunk > 0xFF)
    {
        return std::unexpected(Errc::payload_too_large);
    }
    if (chunk > last_chunk)
    {
        return {};
    }
    const std::span<const std::uint8_t> rest = std::span(*data).subspan(chunk * chunk_size);
    const std::span<const std::uint8_t> content = rest.first(std::min(chunk_size, rest.size()));

    message::ParameterEntry entry;
    entry.route = {host, info_.route.origin};
    entry.number = number;
    entry.chunks_remaining = static_cast<std::uint8_t>(last_chunk - chunk);
    entry.data.assign(content.begin(), content.end());
    return connection_.send(entry);
}

Result<bool>
ParameterServer::write(const message::ParameterWrite &request)
{
    const std::map<std::uint8_t, Parameter>::iterator found = parameters_.find(request.number);
    if (found == parameters_.end())
    {
        return false;
    }
    ParameterValue &current = found->second.value;
    Result<ParameterValue> requested = decode_value(current, request.data);
    if (!requested && requested.error() == Errc::invalid_value)
    {
        return false; // cannot be written
    }

    const Address host = request.route.origin;
    const auto handled = [] { return true; };
    if (parameter::Command *command = std::get_if<parameter::Command>(&current))
    {
        if (requested && command_handler_)
        {
            const parameter::CommandStatus status = std::get<parameter::Command>(*requested).status;
            if (is_expected(status, command->status))
            {
                *command = command_handler_(request.number, status);
            }
        }
        return send_entry(host, request.number, 0).transform(handled);
    }

    if (requested && is_allowed(*requested) &&
        (!write_handler_ || write_handler_(request.number, *requested)))
    {
        current = std::move(*requested);
    }

    // The host compares this with its request to find out whether it was accepted.
    Result<std::vector<std::uint8_t>> data = encode_value(current);
    if (!data)
    {
        return std::unexpected(data.error());
    }
    message::ParameterWrite confirmation;
    confirmation.route = {host, info_.route.origin};
    confirmation.number = request.number;
    confirmation.data = std::move(*data);
    return connection_.send(confirmation).transform(handled);
}

} // namespace crsf
