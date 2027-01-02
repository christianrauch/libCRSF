#pragma once

#include "crsf/connection.hpp"
#include "crsf/parameters.hpp"
#include "crsf/visibility.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <utility>

namespace crsf
{

/// Device side of the parameter protocol, the counterpart of ParameterClient. Stores the
/// parameters and answers requests for them. It never waits for messages itself, so the
/// application receives them and passes them to handle().
class ParameterServer
{
public:
    /// Applies a new value, which is within the limits of the parameter. Returns whether
    /// it is accepted; otherwise the parameter keeps its value.
    using WriteHandler = std::function<bool(std::uint8_t number, const ParameterValue &value)>;

    /// Runs a command and returns its new state. The request is Start, Confirm, Cancel or
    /// Poll. The latter arrives repeatedly until the returned status is Ready. The handler
    /// should return quickly, since the host waits for the state.
    using CommandHandler =
        std::function<parameter::Command(std::uint8_t number, parameter::CommandStatus request)>;

    /// @param connection  used for all replies; must outlive the server
    /// @param info        description of the device. The origin of its route is the address
    ///                    of the device; the number of parameters is filled in.
    /// @param parameters  parameters by number, from 1 without gaps up to at most 254. The
    ///                    children of folders and the root folder 0 are filled in.
    ParameterServer(Connection &connection, message::DeviceInfo info,
                    std::map<std::uint8_t, Parameter> parameters)
        : connection_(connection), info_(std::move(info)), parameters_(std::move(parameters))
    {
    }

    /// @param handler  called when a host changes a value; without it, all values within
    ///                 the limits are accepted
    void
    set_write_handler(WriteHandler handler)
    {
        write_handler_ = std::move(handler);
    }

    /// @param handler  called when a host runs a command; without it, commands have no
    ///                 effect
    void
    set_command_handler(CommandHandler handler)
    {
        command_handler_ = std::move(handler);
    }

    /// @return the parameters with their current values, which the application may change
    std::map<std::uint8_t, Parameter> &
    parameters()
    {
        return parameters_;
    }

    /// Answers a message if it is a ping or a request for a parameter of this device.
    ///
    /// @param message  received message
    /// @return whether the message was such a request; otherwise it is left to the
    ///         application. Errc::invalid_value or Errc::payload_too_large if the device or
    ///         the parameter cannot be represented, or the system error
    CRSF_PUBLIC
    Result<bool>
    handle(const Message &message);

private:
    /// Sends one chunk of a parameter. Chunks that do not exist are not answered.
    ///
    /// @param host    address of the host
    /// @param number  number of the parameter
    /// @param chunk   index of the chunk
    /// @return nothing, or an error as documented for handle()
    Result<void>
    send_entry(Address host, std::uint8_t number, std::uint8_t chunk);

    /// Changes a value or runs a command, and sends the result.
    ///
    /// @param request  request of the host
    /// @return whether there is such a parameter and it can be written, or an error as
    ///         documented for handle()
    Result<bool>
    write(const message::ParameterWrite &request);

    Connection &connection_;
    message::DeviceInfo info_;
    std::map<std::uint8_t, Parameter> parameters_;
    WriteHandler write_handler_;
    CommandHandler command_handler_;
};

} // namespace crsf
