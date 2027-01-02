#include "connected_pair.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <vector>

using namespace crsf;
using namespace std::chrono_literals;

constexpr Route to_receiver{Address::Receiver, Address::FlightController};

/// Numbers of the parameters
constexpr std::uint8_t folder = 1, number = 2, selection = 3, text = 4, action = 5, info = 6;

/// A server and the host that sends requests to it.
class ParameterServerTest : public testing::Test
{
protected:
    ConnectedPair pair;
    ParameterServer server{
        pair.device,
        {{{Address::Broadcast, Address::Receiver}}, "RX", 1, 2, 3, 0, 0},
        {
            {folder, {0, false, "F", parameter::Folder{}}},
            {number, {folder, false, "N", parameter::Int8{{}, 1, -5, 5, 0, ""}}},
            {selection, {0, true, "S", parameter::TextSelection{{}, "a;;b", 0, 0, 2, 0, ""}}},
            {text, {0, false, "T", parameter::String{{}, "abc", 4}}},
            {action, {0, false, "C", parameter::Command{}}},
            {info, {0, false, "I", parameter::Info{{}, std::string(100, 'x')}}},
        },
    };

    /// Sends a message to the server and lets it answer.
    ///
    /// @param message  message from the host
    /// @return whether the server handled it, or the error
    Result<bool>
    request(const Message &message)
    {
        EXPECT_TRUE(pair.host.send(message));
        return server.handle(pair.device.receive(5s).value());
    }

    /// Reads a chunk of a parameter.
    ///
    /// @param parameter  number of the parameter
    /// @param chunk      index of the chunk
    /// @return the answer
    message::ParameterEntry
    read(std::uint8_t parameter, std::uint8_t chunk = 0)
    {
        EXPECT_EQ(request(message::ParameterRead{{to_receiver}, parameter, chunk}), true);
        return pair.host.receive<message::ParameterEntry>(5s).value();
    }

    /// Writes a value.
    ///
    /// @param parameter  number of the parameter
    /// @param data       encoded value
    /// @return the value in the answer
    std::vector<std::uint8_t>
    write(std::uint8_t parameter, const std::vector<std::uint8_t> &data)
    {
        EXPECT_EQ(request(message::ParameterWrite{{to_receiver}, parameter, data}), true);
        return pair.host.receive<message::ParameterWrite>(5s).value().data;
    }
};

TEST_F(ParameterServerTest, AnswersPings)
{
    for (const Address destination : {Address::Broadcast, Address::Receiver})
    {
        EXPECT_EQ(request(message::ParameterPing{{{destination, Address::RemoteControl}}}), true);
        const message::DeviceInfo device = pair.host.receive<message::DeviceInfo>(5s).value();
        EXPECT_EQ(device.route.destination, Address::RemoteControl);
        EXPECT_EQ(device.route.origin, Address::Receiver);
        EXPECT_EQ(device.name, "RX");
        EXPECT_EQ(device.serial_number, 1U);
        EXPECT_EQ(device.parameters_total, info);
    }
}

TEST_F(ParameterServerTest, FillsInFolders)
{
    const message::ParameterEntry root = read(0);
    EXPECT_EQ(root.route.origin, Address::Receiver);
    EXPECT_EQ(root.route.destination, Address::FlightController);
    EXPECT_EQ(root.data, (std::vector<std::uint8_t>{
                             0,
                             0x0B,
                             'R',
                             'X',
                             0,
                             folder,
                             selection,
                             text,
                             action,
                             info,
                             0xFF,
                         }));
    EXPECT_EQ(read(folder).data, (std::vector<std::uint8_t>{0, 0x0B, 'F', 0, number, 0xFF}));
}

TEST_F(ParameterServerTest, MarksTheEndOfTheList)
{
    EXPECT_EQ(read(info + 1).data, (std::vector<std::uint8_t>{0, 0x7F, 0}));
}

TEST_F(ParameterServerTest, SplitsLongParameters)
{
    const message::ParameterEntry first = read(info);
    EXPECT_EQ(first.chunks_remaining, 1);
    EXPECT_EQ(first.data.size(), 56U);
    const message::ParameterEntry last = read(info, 1);
    EXPECT_EQ(last.chunks_remaining, 0);
    EXPECT_EQ(first.data.size() + last.data.size(), 105U);

    // Chunks that do not exist are not answered.
    EXPECT_EQ(request(message::ParameterRead{{to_receiver}, info, 2}), true);
    EXPECT_EQ(pair.host.receive(50ms).error_or(std::error_code()), Errc::timeout);
}

TEST_F(ParameterServerTest, ChecksWrittenValues)
{
    EXPECT_EQ(write(number, {0xFB}), std::vector<std::uint8_t>{0xFB}); // -5
    EXPECT_EQ(write(number, {6}), std::vector<std::uint8_t>{0xFB});
    EXPECT_EQ(write(number, {}), std::vector<std::uint8_t>{0xFB}); // incomplete
    EXPECT_EQ(write(selection, {2}), std::vector<std::uint8_t>{2});
    EXPECT_EQ(write(selection, {3}), std::vector<std::uint8_t>{2});
    EXPECT_EQ(write(selection, {1}), std::vector<std::uint8_t>{2}); // option without a text
    EXPECT_EQ(write(text, {'1', '2', '3', '4', 0}),
              (std::vector<std::uint8_t>{'1', '2', '3', '4', 0}));
    EXPECT_EQ(write(text, {'1', '2', '3', '4', '5', 0}),
              (std::vector<std::uint8_t>{'1', '2', '3', '4', 0}));
    EXPECT_EQ(std::get<parameter::Int8>(server.parameters().at(number).value).value, -5);
}

TEST_F(ParameterServerTest, AsksHandlerAboutValues)
{
    std::vector<int> values;
    server.set_write_handler(
        [&values](std::uint8_t parameter, const ParameterValue &value)
        {
            EXPECT_EQ(parameter, number);
            values.push_back(std::get<parameter::Int8>(value).value);
            return values.back() != 3;
        });
    EXPECT_EQ(write(number, {2}), std::vector<std::uint8_t>{2});
    EXPECT_EQ(write(number, {3}), std::vector<std::uint8_t>{2});
    EXPECT_EQ(write(number, {9}), std::vector<std::uint8_t>{2}); // not within the limits
    EXPECT_EQ(values, (std::vector{2, 3}));
}

TEST_F(ParameterServerTest, RunsCommandsOnlyWhenExpected)
{
    using enum parameter::CommandStatus;
    std::vector<parameter::CommandStatus> requests;
    server.set_command_handler(
        [&requests](std::uint8_t parameter, parameter::CommandStatus status)
        {
            EXPECT_EQ(parameter, action);
            requests.push_back(status);
            parameter::Command state;
            if (status == Start)
            {
                state.status = ConfirmationNeeded;
            }
            else if (status == Confirm)
            {
                state.status = Progress;
            }
            return state;
        });
    const auto send = [this](parameter::CommandStatus status)
    {
        EXPECT_EQ(request(message::ParameterWrite{
                      {to_receiver},
                      action,
                      {static_cast<std::uint8_t>(status)},
                  }),
                  true);
        const message::ParameterEntry entry =
            pair.host.receive<message::ParameterEntry>(5s).value();
        return static_cast<parameter::CommandStatus>(entry.data.at(4));
    };
    EXPECT_EQ(send(Confirm), Ready); // not started
    EXPECT_EQ(send(Poll), Ready);
    EXPECT_EQ(send(Start), ConfirmationNeeded);
    EXPECT_EQ(send(Confirm), Progress);
    EXPECT_EQ(send(Confirm), Progress); // repeated
    EXPECT_EQ(send(Start), Progress);
    EXPECT_EQ(send(Poll), Ready);
    EXPECT_EQ(requests, (std::vector{Start, Confirm, Poll}));
}

TEST_F(ParameterServerTest, LeavesOtherMessages)
{
    constexpr Route to_transmitter{Address::Transmitter, Address::FlightController};
    EXPECT_EQ(request(message::Heartbeat{}), false);
    EXPECT_EQ(request(message::ParameterPing{{to_transmitter}}), false);
    EXPECT_EQ(request(message::ParameterRead{{to_transmitter}, number, 0}), false);
    EXPECT_EQ(request(message::ParameterWrite{{to_transmitter}, number, {1}}), false);
    EXPECT_EQ(request(message::ParameterWrite{{to_receiver}, 0, {1}}), false); // no such parameter
    EXPECT_EQ(request(message::ParameterWrite{{to_receiver}, info, {1}}), false); // has no value
    EXPECT_EQ(pair.host.receive(50ms).error_or(std::error_code()), Errc::timeout);
}

TEST_F(ParameterServerTest, ReportsErrors)
{
    std::get<parameter::Info>(server.parameters().at(info).value).info = std::string("\0", 1);
    EXPECT_EQ(request(message::ParameterRead{{to_receiver}, info, 0}).error_or(std::error_code()),
              Errc::invalid_value);
    std::get<parameter::Info>(server.parameters().at(info).value).info = std::string(20000, 'x');
    EXPECT_EQ(request(message::ParameterRead{{to_receiver}, info, 0}).error_or(std::error_code()),
              Errc::payload_too_large);
}
