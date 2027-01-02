#include "crsf/parameter_client.hpp"

#include "parameters.hpp"

#include <algorithm>
#include <string>

namespace crsf
{

using std::chrono::milliseconds;

namespace
{

/// How often to try before a reply that does not fit is taken as final.
constexpr unsigned max_attempts = 4;

/// Time after which a ping without an answer is repeated.
constexpr milliseconds ping_interval{1000};

/// Time to wait for the confirmation of a write before the value is read back. It also
/// lets the device store the value.
constexpr milliseconds confirmation_time{200};

/// Time to wait for the root folder, which not all devices have.
constexpr milliseconds root_timeout{2000};

/// Longest time between two polls of a command. Devices do not agree on the unit of the
/// interval that they request, so it can be much longer than intended.
constexpr milliseconds max_poll_interval{2000};

/// @param parameter  a parameter or folder
/// @return its name; for folders without the state in parentheses at the end
std::string_view
stable_name(const Parameter &parameter)
{
    const std::string_view name = parameter.name;
    if (std::holds_alternative<parameter::Folder>(parameter.value) && name.ends_with(')'))
    {
        return name.substr(0, name.find(" ("));
    }
    return name;
}

/// @param tree       parameters of a device
/// @param parameter  one of these parameters
/// @return the names of all parent folders and of the parameter, separated by '/',
///         or nullopt if a folder is missing
std::optional<std::string>
full_name_of(const ParameterTree &tree, const Parameter &parameter)
{
    std::string full_name(stable_name(parameter));
    std::uint8_t parent = parameter.parent;
    // The limit ends the search if folders of a faulty device contain each other.
    for (std::size_t depth = 0; parent != 0; ++depth)
    {
        const std::map<std::uint8_t, Parameter>::const_iterator folder =
            tree.parameters.find(parent);
        if (folder == tree.parameters.end() || depth == tree.parameters.size())
        {
            return std::nullopt;
        }
        full_name.insert(0, "/").insert(0, stable_name(folder->second));
        parent = folder->second.parent;
    }
    return full_name;
}

} // namespace

std::optional<std::uint8_t>
ParameterTree::find(std::string_view full_name) const
{
    for (const auto &[number, parameter] : parameters)
    {
        if (number != 0 && full_name_of(*this, parameter) == full_name)
        {
            return number;
        }
    }
    return std::nullopt;
}

ParameterClient::Clock::time_point
ParameterClient::deadline_after(std::optional<milliseconds> timeout)
{
    return timeout ? Clock::now() + *timeout : Clock::time_point::max();
}

ParameterClient::Clock::time_point
ParameterClient::repeat_time(Clock::time_point deadline) const
{
    return std::min(deadline, Clock::now() + repeat_interval_);
}

Result<Message>
ParameterClient::wait_for(Clock::time_point deadline,
                          const std::function<bool(const Message &)> &wanted)
{
    for (;;)
    {
        const milliseconds left = std::chrono::ceil<milliseconds>(deadline - Clock::now());
        if (left.count() <= 0)
        {
            return std::unexpected(Errc::timeout);
        }
        Result<Message> message = connection_.receive(left);
        if (message)
        {
            if (wanted(*message))
            {
                return message;
            }
            if (handler_)
            {
                handler_(*message);
            }
        }
        else if (message.error().category() != error_category())
        { // Undecodable frames count as lost.
            return message;
        }
    }
}

template <class T>
Result<T>
ParameterClient::wait_for(Clock::time_point deadline, Address device, std::uint8_t number)
{
    return wait_for(deadline,
                    [&](const Message &received)
                    {
                        const T *message = std::get_if<T>(&received);
                        return message && message->number == number &&
                               message->route.origin == device &&
                               (message->route.destination == address_ ||
                                message->route.destination == Address::Broadcast);
                    })
        .transform([](Message message) { return std::get<T>(std::move(message)); });
}

Result<std::vector<message::DeviceInfo>>
ParameterClient::discover(Address destination, milliseconds timeout)
{
    std::vector<message::DeviceInfo> devices;
    const Clock::time_point deadline = Clock::now() + timeout;
    do
    {
        if (Result<void> sent = connection_.send(message::ParameterPing{{{destination, address_}}});
            !sent)
        {
            return std::unexpected(sent.error());
        }
        const Clock::time_point repeat = std::min(deadline, Clock::now() + ping_interval);
        for (;;)
        {
            const Result<Message> message = wait_for(
                repeat,
                [destination](const Message &received)
                {
                    const message::DeviceInfo *info = std::get_if<message::DeviceInfo>(&received);
                    return info &&
                           (destination == Address::Broadcast || info->route.origin == destination);
                });
            if (!message && message.error() == Errc::timeout)
            {
                break;
            }
            if (!message)
            {
                return std::unexpected(message.error());
            }
            const message::DeviceInfo &device = std::get<message::DeviceInfo>(*message);
            const std::vector<message::DeviceInfo>::iterator known =
                std::ranges::find_if(devices, [&device](const message::DeviceInfo &other)
                                     { return other.route.origin == device.route.origin; });
            if (known != devices.end())
            {
                *known = device;
            }
            else
            {
                devices.push_back(device);
            }
        }
    } while (devices.empty() && Clock::now() < deadline);
    return devices;
}

Result<message::ParameterEntry>
ParameterClient::request_chunk(Clock::time_point deadline, Address device, std::uint8_t number,
                               std::uint8_t chunk, std::optional<std::uint8_t> expected_remaining)
{
    message::ParameterRead request;
    request.route = {device, address_};
    request.number = number;
    request.chunk = chunk;
    for (unsigned mismatches = 0; mismatches < max_attempts;)
    {
        if (Result<void> sent = connection_.send(request); !sent)
        {
            return std::unexpected(sent.error());
        }
        const Clock::time_point repeat = repeat_time(deadline);
        bool mismatch = false;
        Result<message::ParameterEntry> entry =
            wait_for<message::ParameterEntry>(repeat, device, number);
        // Another chunk is a late reply to an earlier attempt.
        while (entry && expected_remaining && entry->chunks_remaining != *expected_remaining)
        {
            mismatch = true;
            entry = wait_for<message::ParameterEntry>(repeat, device, number);
        }
        if (entry || entry.error() != Errc::timeout || Clock::now() >= deadline)
        {
            return entry;
        }
        mismatches += mismatch;
    }
    return std::unexpected(Errc::malformed_payload); // the parameter changed meanwhile
}

Result<Parameter>
ParameterClient::complete(Clock::time_point deadline, Address device, message::ParameterEntry entry)
{
    std::vector<std::uint8_t> data = std::move(entry.data);
    for (std::uint8_t chunk = 1; entry.chunks_remaining > 0; ++chunk)
    {
        const std::uint8_t remaining = static_cast<std::uint8_t>(entry.chunks_remaining - 1);
        Result<message::ParameterEntry> next =
            request_chunk(deadline, device, entry.number, chunk, remaining);
        if (!next)
        {
            return std::unexpected(next.error());
        }
        entry = std::move(*next);
        data.insert(data.end(), entry.data.begin(), entry.data.end());
    }
    return decode_parameter(data);
}

Result<Parameter>
ParameterClient::read(Address device, std::uint8_t number, std::optional<milliseconds> timeout)
{
    return read_until(deadline_after(timeout), device, number);
}

Result<Parameter>
ParameterClient::read_until(Clock::time_point deadline, Address device, std::uint8_t number)
{
    for (unsigned attempt = 1;; ++attempt)
    {
        Result<message::ParameterEntry> first =
            request_chunk(deadline, device, number, 0, std::nullopt);
        if (!first)
        {
            return std::unexpected(first.error());
        }
        Result<Parameter> parameter = complete(deadline, device, std::move(*first));
        if (parameter && std::holds_alternative<parameter::OutOfRange>(parameter->value))
        {
            return std::unexpected(Errc::out_of_range);
        }
        // Chunks do not contain their index, so the late reply to an earlier request may
        // have been taken for the first chunk. Its content then rarely makes sense.
        const bool doubtful = parameter
                                  ? std::holds_alternative<parameter::Unknown>(parameter->value)
                                  : parameter.error() == Errc::malformed_payload;
        if (!doubtful || attempt == max_attempts)
        {
            return parameter;
        }
    }
}

Result<ParameterTree>
ParameterClient::read_all(const message::DeviceInfo &device, std::optional<milliseconds> timeout)
{
    ParameterTree tree;
    for (unsigned number = 0; number <= device.parameters_total; ++number)
    {
        const std::uint8_t n = static_cast<std::uint8_t>(number);
        Result<Parameter> parameter =
            read(device.route.origin, n, n > 0 ? timeout : timeout.value_or(root_timeout));
        if (parameter)
        {
            tree.parameters.emplace(n, std::move(*parameter));
        }
        else if (parameter.error() == Errc::out_of_range)
        {
            if (n > 0)
            {
                break; // end of the list
            }
        }
        else if (parameter.error().category() == error_category())
        {
            if (n > 0) // devices need not support a root folder
            {
                tree.missing.push_back(n);
            }
        }
        else
        {
            return std::unexpected(parameter.error());
        }
    }
    return tree;
}

Result<void>
ParameterClient::send_value(Address device, std::uint8_t number, std::vector<std::uint8_t> data)
{
    message::ParameterWrite request;
    request.route = {device, address_};
    request.number = number;
    request.data = std::move(data);
    return connection_.send(request);
}

Result<void>
ParameterClient::write(Address device, std::uint8_t number, const ParameterValue &value,
                       std::optional<milliseconds> timeout)
{
    const Clock::time_point deadline = deadline_after(timeout);
    // Repeating a command would execute it again, see execute().
    if (std::holds_alternative<parameter::Command>(value))
    {
        return std::unexpected(Errc::invalid_value);
    }
    const Result<std::vector<std::uint8_t>> data = encode_value(value);
    if (!data)
    {
        return std::unexpected(data.error());
    }

    if (Result<void> sent = send_value(device, number, *data); !sent)
    {
        return sent;
    }
    const Result<message::ParameterWrite> reply = wait_for<message::ParameterWrite>(
        std::min(deadline, Clock::now() + confirmation_time), device, number);
    if (reply)
    {
        return reply->data == *data ? Result<void>{} : std::unexpected(Errc::value_rejected);
    }
    if (reply.error() != Errc::timeout)
    {
        return std::unexpected(reply.error());
    }

    // Not all devices confirm, and either frame may have been lost. Check the
    // actual value and only repeat the write if necessary. An ExpressLRS transmitter
    // may not answer for about a second after a write.
    for (unsigned attempt = 1;; ++attempt)
    {
        const Result<Parameter> parameter = read_until(deadline, device, number);
        if (!parameter)
        {
            return std::unexpected(parameter.error());
        }
        if (encode_value(parameter->value) == data)
        {
            return {};
        }
        if (attempt == max_attempts)
        {
            return std::unexpected(Errc::value_rejected);
        }
        if (Result<void> sent = send_value(device, number, *data); !sent)
        {
            return sent;
        }
    }
}

Result<parameter::Command>
ParameterClient::execute(Address device, std::uint8_t number, const ConfirmHandler &confirm,
                         std::optional<milliseconds> timeout)
{
    Clock::time_point deadline = deadline_after(timeout);
    const Result<Parameter> parameter = read_until(deadline, device, number);
    if (!parameter)
    {
        return std::unexpected(parameter.error());
    }
    if (!std::holds_alternative<parameter::Command>(parameter->value))
    {
        return std::unexpected(Errc::invalid_value);
    }

    const auto send_status = [&](parameter::CommandStatus status)
    { return send_value(device, number, {static_cast<std::uint8_t>(status)}); };

    // Start, Confirm and Cancel are sent only once, since repeating them could
    // trigger the action twice. If the reply is lost, polling recovers it.
    if (Result<void> sent = send_status(parameter::CommandStatus::Start); !sent)
    {
        return std::unexpected(sent.error());
    }
    milliseconds interval = repeat_interval_; // until the device states another one
    bool cancelled = false;
    for (;;)
    {
        const Result<Parameter> state =
            wait_for<message::ParameterEntry>(std::min(deadline, Clock::now() + interval), device,
                                              number)
                .and_then([&](message::ParameterEntry entry)
                          { return complete(deadline, device, std::move(entry)); });
        if (!state)
        {
            if (state.error().category() != error_category())
            {
                return std::unexpected(state.error());
            }
            if (Clock::now() >= deadline)
            {
                return std::unexpected(Errc::timeout);
            }
            if (Result<void> sent = send_status(parameter::CommandStatus::Poll); !sent)
            {
                return std::unexpected(sent.error());
            }
            continue;
        }

        const parameter::Command *command = std::get_if<parameter::Command>(&state->value);
        if (!command)
        {
            return std::unexpected(Errc::invalid_value); // not a command parameter
        }
        if (command->status == parameter::CommandStatus::Ready)
        {
            return cancelled ? Result<parameter::Command>(std::unexpected(Errc::cancelled))
                             : *command;
        }
        if (command->timeout.count() > 0)
        {
            interval = std::min(command->timeout, max_poll_interval);
        }
        if (command->status == parameter::CommandStatus::ConfirmationNeeded)
        {
            const Clock::time_point asked = Clock::now();
            cancelled = !confirm || !confirm(*command);
            if (timeout)
            {
                deadline += Clock::now() - asked;
            }
            if (Result<void> sent = send_status(cancelled ? parameter::CommandStatus::Cancel
                                                          : parameter::CommandStatus::Confirm);
                !sent)
            {
                return std::unexpected(sent.error());
            }
        }
    }
}

} // namespace crsf
