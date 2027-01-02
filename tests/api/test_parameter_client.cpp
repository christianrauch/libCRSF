// Faulty and unusual devices. The communication tests cover the usual requests.
#include "connected_pair.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <set>
#include <thread>
#include <utility>
#include <vector>

using namespace crsf;
using namespace std::chrono_literals;

/// @param number     number of the parameter
/// @param remaining  number of chunks that follow
/// @param data       content of the chunk
/// @return the message from the receiver
static Message
entry(std::uint8_t number, std::uint8_t remaining, const std::vector<std::uint8_t> &data)
{
    return message::ParameterEntry{
        {{Address::FlightController, Address::Receiver}},
        number,
        remaining,
        data,
    };
}

/// @param status   status of the command
/// @param timeout  requested poll interval in units of 100 ms
/// @return the message from the receiver with the state of a command
static Message
command_entry(parameter::CommandStatus status, std::uint8_t timeout)
{
    return entry(1, 0, {0, 0x0D, 'C', 0, static_cast<std::uint8_t>(status), timeout, 0});
}

TEST(ParameterClient, DoesNotExecuteOtherParameters)
{
    std::atomic<int> writes = 0;
    ConnectedPair pair;
    ParameterClient client(pair.host);
    const std::jthread device =
        run_device(pair.device,
                   [&](const Message &message)
                   {
                       writes += std::holds_alternative<message::ParameterWrite>(message);
                       EXPECT_TRUE(pair.device.send(
                           entry(1, 0, {0, 0x09, 'S', 0, 'a', ';', 'b', 0, 0, 0, 1, 0, 0})));
                   });
    EXPECT_EQ(client.execute(Address::Receiver, 1, {}, 5s).error_or(std::error_code()),
              Errc::invalid_value);
    EXPECT_EQ(writes, 0);
}

TEST(ParameterClient, ReportsCancelledCommands)
{
    using enum parameter::CommandStatus;
    ConnectedPair pair;
    ParameterClient client(pair.host);
    const std::jthread device = run_device(
        pair.device,
        [&](const Message &message)
        {
            const message::ParameterWrite *write = std::get_if<message::ParameterWrite>(&message);
            const bool started = write && write->data.at(0) == static_cast<std::uint8_t>(Start);
            EXPECT_TRUE(pair.device.send(command_entry(started ? ConfirmationNeeded : Ready, 1)));
        });
    EXPECT_EQ(client.execute(Address::Receiver, 1, {}, 5s).error_or(std::error_code()),
              Errc::cancelled);
    EXPECT_TRUE(
        client.execute(Address::Receiver, 1, [](const parameter::Command &) { return true; }, 5s));
}

TEST(ParameterClient, PollsCommandsAtTheRequestedInterval)
{
    using enum parameter::CommandStatus;
    std::atomic<int> polls = 0;
    ConnectedPair pair;
    ParameterClient client(pair.host);
    const std::jthread device =
        run_device(pair.device,
                   [&](const Message &message)
                   {
                       const message::ParameterWrite *write =
                           std::get_if<message::ParameterWrite>(&message);
                       polls += write && write->data.at(0) == static_cast<std::uint8_t>(Poll);
                       EXPECT_TRUE(pair.device.send(command_entry(write ? Progress : Ready, 2)));
                   });
    EXPECT_EQ(client.execute(Address::Receiver, 1, {}, 1s).error_or(std::error_code()),
              Errc::timeout);
    EXPECT_GE(polls, 1);
    EXPECT_LE(polls, 5); // every 200 ms
}

TEST(ParameterClient, DiscoversOnlyTheRequestedDevice)
{
    ConnectedPair pair;
    ParameterClient client(pair.host);
    const std::jthread device =
        run_device(pair.device,
                   [&](const Message &)
                   {
                       message::DeviceInfo receiver;
                       receiver.route = {Address::FlightController, Address::Receiver};
                       message::DeviceInfo transmitter;
                       transmitter.route = {Address::FlightController, Address::Transmitter};
                       EXPECT_TRUE(pair.device.send(receiver));
                       EXPECT_TRUE(pair.device.send(transmitter));
                   });
    const std::vector<message::DeviceInfo> found = client.discover(Address::Transmitter).value();
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].route.origin, Address::Transmitter);
    EXPECT_EQ(client.discover().value().size(), 2U);
}

TEST(ParameterClient, DoesNotNeedRootFolder)
{
    ConnectedPair pair;
    ParameterClient client(pair.host);
    const std::jthread device = run_device(
        pair.device,
        [&](const Message &message)
        {
            const std::uint8_t number = std::get<message::ParameterRead>(message).number;
            if (number != 0)
            {
                EXPECT_TRUE(pair.device.send(entry(number, 0, {0, 0x0C, 'I', 0, 'x', 0})));
            }
        });
    message::DeviceInfo info;
    info.route = {Address::FlightController, Address::Receiver};
    info.parameters_total = 2;
    const ParameterTree tree = client.read_all(info).value();
    EXPECT_EQ(tree.parameters.size(), 2U);
    EXPECT_TRUE(tree.missing.empty());
}

TEST(ParameterClient, RecoversFromLateChunk)
{
    const Message first = entry(1, 1, {0, 0x0C, 'N', 'a'});
    const Message last = entry(1, 0, {'m', 'e', 0, 'x', 0});
    bool late = true;
    ConnectedPair pair;
    ParameterClient client(pair.host);
    const std::jthread device = run_device(
        pair.device,
        [&](const Message &message)
        {
            const bool is_first = std::get<message::ParameterRead>(message).chunk == 0;
            if (!is_first || std::exchange(late, false)) // the answer to an earlier request
            {
                EXPECT_TRUE(pair.device.send(last));
            }
            if (is_first)
            {
                EXPECT_TRUE(pair.device.send(first));
            }
        });
    const Result<Parameter> parameter = client.read(Address::Receiver, 1, 5s);
    ASSERT_TRUE(parameter) << parameter.error().message();
    EXPECT_EQ(parameter->name, "Name");
}

TEST(ParameterClient, RepeatsLostRequests)
{
    ConnectedPair pair;
    message::DeviceInfo info;
    info.route.origin = Address::Receiver;
    info.name = "RX";
    constexpr std::uint8_t silent = 3;
    ParameterServer server(pair.device, info,
                           {
                               {1, {0, false, "Text", parameter::Info{{}, std::string(100, 'x')}}},
                               {2, {0, false, "Number", parameter::Uint8{{}, 5, 0, 9, 0, ""}}},
                               {silent, {0, false, "Silent", parameter::Info{}}},
                           });
    bool first_ping = true;
    std::set<std::pair<std::uint8_t, std::uint8_t>> seen;
    const std::jthread device = run_device(
        pair.device,
        [&](const Message &message)
        {
            EXPECT_TRUE(pair.device.send(message::LinkStatistics{}));
            if (std::holds_alternative<message::ParameterPing>(message) &&
                std::exchange(first_ping, false))
            {
                return;
            }
            if (const message::ParameterRead *read = std::get_if<message::ParameterRead>(&message);
                read && (read->number == silent || seen.emplace(read->number, read->chunk).second))
            {
                return;
            }
            EXPECT_TRUE(server.handle(message));
        });

    ParameterClient client(pair.host, Address::FlightController, 100ms);
    int telemetry = 0;
    client.set_message_handler(
        [&telemetry](const Message &message)
        { telemetry += std::holds_alternative<message::LinkStatistics>(message); });
    const std::vector<message::DeviceInfo> devices = client.discover().value();
    ASSERT_EQ(devices.size(), 1U);
    const ParameterTree tree = client.read_all(devices[0], 1s).value();
    EXPECT_EQ(tree.missing, std::vector{silent});
    ASSERT_EQ(tree.parameters.size(), 3U);
    EXPECT_EQ(std::get<parameter::Info>(tree.parameters.at(1).value).info, std::string(100, 'x'));
    EXPECT_EQ(client.read(Address::Receiver, silent, 200ms).error_or(std::error_code()),
              Errc::timeout);
    EXPECT_GT(telemetry, 0);
}

TEST(ParameterClient, ReadsValueBackWithoutConfirmation)
{
    ConnectedPair pair;
    ParameterClient client(pair.host, Address::FlightController, 100ms);
    std::uint8_t value = 1;
    int ignored_reads = 5; // like an ExpressLRS transmitter after a write
    const std::jthread device = run_device(
        pair.device,
        [&](const Message &message)
        {
            if (const message::ParameterWrite *write =
                    std::get_if<message::ParameterWrite>(&message))
            {
                value = write->data.at(0);
            }
            else if (ignored_reads-- <= 0)
            {
                EXPECT_TRUE(pair.device.send(entry(1, 0, {0, 0x00, 'N', 0, value, 0, 9, 1, 0})));
            }
        });
    EXPECT_TRUE(client.write(Address::Receiver, 1, parameter::Uint8{{}, 5, 0, 9, 1, ""}, 5s));
}

TEST(ParameterClient, ReportsRejectedValues)
{
    ConnectedPair pair;
    ParameterClient client(pair.host);
    const std::jthread device = run_device(pair.device,
                                           [&](const Message &)
                                           {
                                               EXPECT_TRUE(pair.device.send(message::ParameterWrite{
                                                   {{Address::FlightController, Address::Receiver}},
                                                   1,
                                                   {9},
                                               }));
                                           });
    EXPECT_EQ(client.write(Address::Receiver, 1, parameter::Uint8{{}, 200, 0, 9, 1, ""}, 5s)
                  .error_or(std::error_code()),
              Errc::value_rejected);
    EXPECT_EQ(
        client.write(Address::Receiver, 1, parameter::Command{}, 5s).error_or(std::error_code()),
        Errc::invalid_value);
}

TEST(ParameterClient, PollsWhenTheReplyToACommandIsLost)
{
    using enum parameter::CommandStatus;
    ConnectedPair pair;
    ParameterClient client(pair.host, Address::FlightController, 100ms);
    std::atomic<int> starts = 0;
    const std::jthread device =
        run_device(pair.device,
                   [&](const Message &message)
                   {
                       const message::ParameterWrite *write =
                           std::get_if<message::ParameterWrite>(&message);
                       if (write && write->data.at(0) == static_cast<std::uint8_t>(Start))
                       {
                           ++starts;
                       }
                       else
                       {
                           EXPECT_TRUE(pair.device.send(command_entry(Ready, 1)));
                       }
                   });
    EXPECT_TRUE(client.execute(Address::Receiver, 1, {}, 5s));
    EXPECT_EQ(starts, 1);
}

TEST(ParameterClient, ConfirmationDoesNotCountAsWaiting)
{
    using enum parameter::CommandStatus;
    ConnectedPair pair;
    ParameterClient client(pair.host);
    const std::jthread device = run_device(
        pair.device,
        [&](const Message &message)
        {
            const message::ParameterWrite *write = std::get_if<message::ParameterWrite>(&message);
            const bool started = write && write->data.at(0) == static_cast<std::uint8_t>(Start);
            EXPECT_TRUE(pair.device.send(command_entry(started ? ConfirmationNeeded : Ready, 1)));
        });
    EXPECT_TRUE(client.execute(
        Address::Receiver, 1,
        [](const parameter::Command &)
        {
            std::this_thread::sleep_for(1500ms);
            return true;
        },
        1s));
}
