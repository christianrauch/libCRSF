#pragma once

#include "crsf/connection.hpp"
#include "crsf/parameters.hpp"
#include "crsf/visibility.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

namespace crsf
{

/// All parameters of a device. Folders contain the numbers of their children.
struct ParameterTree
{
    std::map<std::uint8_t, Parameter> parameters; ///< By number; 0 is the root folder.
    std::vector<std::uint8_t> missing;            ///< Could not be read.

    /// Finds a parameter or folder by its full name, since its number depends on
    /// the device and its firmware.
    ///
    /// @param full_name  names of all parent folders and of the parameter, separated
    ///                   by '/', e.g. "TX Power/Max Power". ExpressLRS appends the
    ///                   state to the names of some folders, as in
    ///                   "TX Power (10/10mW)". This part in parentheses is omitted.
    /// @return the number, or nullopt if there is no such parameter
    CRSF_PUBLIC
    std::optional<std::uint8_t>
    find(std::string_view full_name) const;
};

/// Host side of the parameter protocol. Calls block until the device replied, and
/// repeat requests without a reply. Without a timeout, they wait indefinitely, except
/// for discover() and for the root folder in read_all(). Messages unrelated to the
/// current request are passed to the message handler.
class ParameterClient
{
public:
    /// Receives messages that are unrelated to the current request.
    using MessageHandler = std::function<void(const Message &)>;

    /// Decides about a command that requests confirmation: true confirms it,
    /// false cancels it.
    using ConfirmHandler = std::function<bool(const parameter::Command &)>;

    /// Default time after which a request without a reply is repeated.
    static constexpr std::chrono::milliseconds default_repeat_interval{500};

    /// Default time after which to give up if no device answers a ping.
    static constexpr std::chrono::milliseconds default_discover_timeout{5000};

    /// @param connection       used for all requests; must outlive the client
    /// @param own_address      origin of all requests, to which devices reply
    /// @param repeat_interval  time after which a request without a reply is repeated
    explicit ParameterClient(Connection &connection,
                             Address own_address = Address::FlightController,
                             std::chrono::milliseconds repeat_interval = default_repeat_interval)
        : connection_(connection), address_(own_address), repeat_interval_(repeat_interval)
    {
    }

    /// @param handler  called with every message that is not part of the current
    ///                 request, e.g. telemetry
    void
    set_message_handler(MessageHandler handler)
    {
        handler_ = std::move(handler);
    }

    /// Pings devices every second until at least one answers, and collects all answers
    /// that arrive within that second.
    ///
    /// @param destination  address of a single device, or all devices. Answers of other
    ///                     devices than the requested one are ignored.
    /// @param timeout      time after which to give up if no device answers
    /// @return the answers, possibly none, or the system error. The address of a
    ///         device is the origin of its route.
    CRSF_PUBLIC
    Result<std::vector<message::DeviceInfo>>
    discover(Address destination = Address::Broadcast,
             std::chrono::milliseconds timeout = default_discover_timeout);

    /// Reads one parameter.
    ///
    /// @param device   address of the device
    /// @param number   number of the parameter; 0 is the root folder
    /// @param timeout  longest time to wait; without it, wait indefinitely
    /// @return the parameter, Errc::out_of_range if it does not exist,
    ///         Errc::timeout if the device did not reply in time, another Errc if
    ///         the reply could not be decoded, or the system error
    CRSF_PUBLIC
    Result<Parameter>
    read(Address device, std::uint8_t number,
         std::optional<std::chrono::milliseconds> timeout = std::nullopt);

    /// Reads the root folder and all parameters of a device.
    ///
    /// @param device   a device found by discover()
    /// @param timeout  longest time to wait for each parameter; without it, wait
    ///                 indefinitely, except for the root folder, which is optional
    /// @return the parameters, where those that could not be read are listed as
    ///         missing, or the system error
    CRSF_PUBLIC
    Result<ParameterTree>
    read_all(const message::DeviceInfo &device,
             std::optional<std::chrono::milliseconds> timeout = std::nullopt);

    /// Changes the value of a parameter. If the device does not confirm, the
    /// parameter is read back to verify the change.
    ///
    /// @param device   address of the device
    /// @param number   number of the parameter
    /// @param value    parameter with the new value, best changed in the result of
    ///                 read(). Its other fields are ignored, except for the number of
    ///                 decimal places of parameter::Float, which must be that of the
    ///                 device.
    /// @param timeout  longest time to wait; without it, wait indefinitely
    /// @return Errc::invalid_value for types that cannot be written,
    ///         Errc::value_rejected if the device did not accept the value,
    ///         Errc::timeout or another Errc if the change could not be verified,
    ///         or the system error
    CRSF_PUBLIC
    Result<void>
    write(Address device, std::uint8_t number, const ParameterValue &value,
          std::optional<std::chrono::milliseconds> timeout = std::nullopt);

    /// Starts a command parameter and polls it until it is ready again. The interval
    /// is parameter::Command::timeout, but at most 2 s. Reads the parameter first, as
    /// starting a parameter that is not a command would change its value.
    ///
    /// @param device   address of the device
    /// @param number   number of the command parameter
    /// @param confirm  decides about requested confirmations; without it, they
    ///                 are cancelled
    /// @param timeout  longest time to wait, not counting the time that `confirm`
    ///                 takes; without it, wait indefinitely. Commands that end the
    ///                 connection to the device never finish.
    /// @return the final state of the command, Errc::cancelled if it was not
    ///         confirmed, Errc::invalid_value if the parameter is not a command,
    ///         Errc::out_of_range if it does not exist, Errc::timeout if it did not
    ///         finish in time, another Errc if the parameter could not be decoded,
    ///         or the system error
    CRSF_PUBLIC
    Result<parameter::Command>
    execute(Address device, std::uint8_t number, const ConfirmHandler &confirm = {},
            std::optional<std::chrono::milliseconds> timeout = std::nullopt);

private:
    using Clock = std::chrono::steady_clock;

    /// @param timeout  longest time to wait, if limited
    /// @return the time at which to give up
    static Clock::time_point
    deadline_after(std::optional<std::chrono::milliseconds> timeout);

    /// @param deadline  time at which to give up
    /// @return the time at which to repeat a request that is sent now
    Clock::time_point
    repeat_time(Clock::time_point deadline) const;

    /// Waits for a wanted message. Others go to the message handler.
    ///
    /// @param deadline  time at which to give up
    /// @param wanted    whether to return a message
    /// @return the message, Errc::timeout, or the system error
    Result<Message>
    wait_for(Clock::time_point deadline, const std::function<bool(const Message &)> &wanted);

    /// Waits for a message of a device about one parameter.
    ///
    /// @tparam T        message::ParameterEntry or message::ParameterWrite
    /// @param deadline  time at which to give up
    /// @param device    address of the device
    /// @param number    number of the parameter
    /// @return the message, Errc::timeout, or the system error
    template <class T>
    Result<T>
    wait_for(Clock::time_point deadline, Address device, std::uint8_t number);

    /// Requests one chunk of a parameter, and repeats the request if necessary.
    ///
    /// @param deadline            time at which to give up
    /// @param device              address of the device
    /// @param number              number of the parameter
    /// @param chunk               index of the chunk
    /// @param expected_remaining  number of chunks that must follow it, if known
    /// @return the chunk, Errc::timeout, Errc::malformed_payload if only other chunks
    ///         arrive, or the system error
    Result<message::ParameterEntry>
    request_chunk(Clock::time_point deadline, Address device, std::uint8_t number,
                  std::uint8_t chunk, std::optional<std::uint8_t> expected_remaining);

    /// Reads the remaining chunks of a parameter.
    ///
    /// @param deadline  time at which to give up
    /// @param device    address of the device
    /// @param first     first chunk
    /// @return the parameter, Errc::timeout, Errc::malformed_payload, or the system
    ///         error
    Result<Parameter>
    complete(Clock::time_point deadline, Address device, message::ParameterEntry first);

    /// Implements the public read() with a deadline.
    ///
    /// @param deadline  time at which to give up
    /// @param device    address of the device
    /// @param number    number of the parameter
    /// @return as documented for the public read()
    Result<Parameter>
    read_until(Clock::time_point deadline, Address device, std::uint8_t number);

    /// Sends a message::ParameterWrite.
    ///
    /// @param device  address of the device
    /// @param number  number of the parameter
    /// @param data    encoded value
    /// @return the error of Connection::send(), if any
    Result<void>
    send_value(Address device, std::uint8_t number, std::vector<std::uint8_t> data);

    Connection &connection_;
    Address address_;
    std::chrono::milliseconds repeat_interval_;
    MessageHandler handler_;
};

} // namespace crsf
