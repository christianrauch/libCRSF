#include "comparison.hpp"
#include "connected_pair.hpp"
#include "samples.hpp"

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <random>
#include <thread>

using namespace crsf;
using namespace std::chrono_literals;

constexpr message::Heartbeat sample{{}, 123};

/// @param message  received message or error
/// @return whether it is the sample
static bool
is_sample(const Result<Message> &message)
{
    const message::Heartbeat *heartbeat =
        message ? std::get_if<message::Heartbeat>(&*message) : nullptr;
    return heartbeat && heartbeat->origin_address == sample.origin_address;
}

TEST(Connection, DescribesThePort)
{
    const ConnectedPair pair;
    EXPECT_EQ(pair.host.device(), pair.line.devices[0]);
    EXPECT_EQ(pair.host.baud_rate(), default_baud_rate);
    EXPECT_FALSE(Connection::open("does-not-exist"));
}

TEST(Connection, CanBeMoved)
{
    ConnectedPair pair;
    Connection moved = std::move(pair.host);
    ASSERT_TRUE(moved.send(sample));
    EXPECT_TRUE(is_sample(pair.device.receive(5s)));
    pair.host = std::move(moved);
    ASSERT_TRUE(pair.device.send(sample));
    EXPECT_TRUE(is_sample(pair.host.receive(5s)));
    EXPECT_EQ(pair.host.statistics().frames, 1U);
}

TEST(Connection, TimesOut)
{
    ConnectedPair pair;
    for (const std::chrono::milliseconds timeout : {0ms, 1ms, 100ms})
    {
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        EXPECT_EQ(pair.host.receive(timeout).error_or(std::error_code()), Errc::timeout);
        const std::chrono::steady_clock::duration elapsed =
            std::chrono::steady_clock::now() - start;
        EXPECT_GE(elapsed, timeout);
        EXPECT_LT(elapsed, timeout + 5s);
    }
}

TEST(Connection, LosesNothingWhenItTimesOut)
{
    constexpr int total = 300;
    ConnectedPair pair;
    std::thread sender(
        [&]
        {
            for (int i = 0; i < total; ++i)
            {
                EXPECT_TRUE(pair.device.send(sample));
                std::this_thread::sleep_for(1ms);
            }
        });
    int received = 0;
    const std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + 15s;
    while (received < total && std::chrono::steady_clock::now() < deadline)
    {
        received += is_sample(pair.host.receive(1ms));
    }
    sender.join();
    EXPECT_EQ(received, total);
    EXPECT_EQ(pair.host.statistics().discarded_bytes, 0U);
}

TEST(Connection, RejectsInvalidMessages)
{
    ConnectedPair pair;
    const message::Raw too_large{
        Address::FlightController,
        static_cast<FrameType>(0x27),
        {},
        std::vector<std::uint8_t>(61),
    };
    EXPECT_EQ(pair.host.send(too_large).error_or(std::error_code()), Errc::payload_too_large);
}

TEST(Connection, WaitsForOneTypeOfMessage)
{
    ConnectedPair pair;
    // Too short for this type of message
    const message::Raw incomplete{Address::FlightController, FrameType::Gps, {}, {1}};
    ASSERT_TRUE(pair.device.send(sample));
    ASSERT_TRUE(pair.device.send(incomplete));                 // not of interest
    ASSERT_TRUE(pair.device.send(message::GamePoints{{}, 5})); // same frame type
    ASSERT_TRUE(pair.device.send(message::GameCommand{{}, 42}));
    const Result<message::GameCommand> command = pair.host.receive<message::GameCommand>(5s);
    ASSERT_TRUE(command) << command.error().message();
    EXPECT_EQ(command->code, 42);

    const message::Raw unknown{Address::FlightController, static_cast<FrameType>(0x27), {}, {1, 2}};
    ASSERT_TRUE(pair.device.send(sample));
    ASSERT_TRUE(pair.device.send(unknown));
    const Result<message::Raw> raw = pair.host.receive<message::Raw>(5s);
    ASSERT_TRUE(raw) << raw.error().message();
    EXPECT_EQ(raw->payload, unknown.payload);

    ASSERT_TRUE(pair.device.send(incomplete));
    EXPECT_EQ(pair.host.receive<message::Gps>(5s).error_or(std::error_code()),
              Errc::malformed_payload);

    // Other messages do not extend the timeout.
    std::atomic<bool> stop = false;
    std::thread others(
        [&]
        {
            while (!stop && pair.device.send(sample))
            {
                std::this_thread::sleep_for(5ms);
            }
        });
    const Result<message::Gps> missing = pair.host.receive<message::Gps>(100ms);
    stop = true;
    others.join();
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error_or(std::error_code()), Errc::timeout);
}

#ifdef _WIN32

// The pseudo terminals of the other systems are not found by the search.
TEST(Connection, FindsDevice)
{
    const VirtualSerialLine line;
    Connection device = Connection::open(line.devices[1]).value();
    std::atomic<bool> stop = false;
    std::thread telemetry(
        [&]
        {
            while (!stop && device.send(sample))
            {
                std::this_thread::sleep_for(20ms);
            }
        });
    const Result<Connection> found = Connection::open();
    stop = true;
    telemetry.join();
    ASSERT_TRUE(found) << found.error().message();
    EXPECT_EQ(found->device(), line.devices[0]);
}

#else

// The following tests send invalid data, which a Connection cannot do. They need pseudo
// terminals, which do not exist on Windows.

/// Converts messages to the bytes that a Connection transmits.
class Encoder
{
public:
    std::vector<std::uint8_t>
    operator()(const Message &message)
    {
        std::array<std::uint8_t, 256> buffer;
        if (!connection_.send(message))
        {
            throw std::runtime_error("cannot send a message");
        }
        const ssize_t count = ::read(terminal_.master, buffer.data(), buffer.size());
        if (count <= 0)
        {
            throw std::runtime_error("cannot read from a pseudo terminal");
        }
        return {buffer.begin(), buffer.begin() + count};
    }

private:
    PseudoTerminal terminal_;
    Connection connection_ = Connection::open(terminal_.device).value();
};

/// Sends a complete frame behind noise that announces a longer one.
///
/// @param terminal  terminal to write to
static void
send_hidden_frame(const PseudoTerminal &terminal)
{
    std::vector<std::uint8_t> data{0xC8, 62, 0x16};
    const std::vector<std::uint8_t> frame = Encoder()(sample);
    data.insert(data.end(), frame.begin(), frame.end());
    ASSERT_TRUE(terminal.write(data));
}

TEST(Connection, CannotBeOpenedTwice)
{
    if (::geteuid() == 0)
    {
        GTEST_SKIP() << "root may open locked ports";
    }
#ifdef __APPLE__
    GTEST_SKIP() << "macOS enforces the lock for serial ports, but not for pseudo terminals";
#endif

    const PseudoTerminal terminal;
    const Result<Connection> first = Connection::open(terminal.device);
    ASSERT_TRUE(first) << first.error().message();
    const Result<Connection> second = Connection::open(terminal.device);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.error_or(std::error_code()), std::errc::device_or_resource_busy);
}

TEST(Connection, FindsHiddenFrameWhenLineIsSilent)
{
    const PseudoTerminal terminal;
    Connection connection = Connection::open(terminal.device).value();
    send_hidden_frame(terminal);
    EXPECT_TRUE(is_sample(connection.receive(5s)));
}

TEST(Connection, FindsHiddenFrameWhenPortFails)
{
    PseudoTerminal terminal;
    Connection connection = Connection::open(terminal.device).value();
    send_hidden_frame(terminal);
    // Too short for the line to count as silent, unless the machine is busy.
    Result<Message> message = connection.receive(10ms);
    terminal.unplug();
    if (!message)
    {
        message = connection.receive(5s);
    }
    EXPECT_TRUE(is_sample(message));
    const Result<Message> failed = connection.receive(5s);
    ASSERT_FALSE(failed);
    EXPECT_NE(failed.error_or(std::error_code()), Errc::timeout);
}

TEST(Connection, FindsMessagesBetweenNoise)
{
    const PseudoTerminal terminal;
    Connection connection = Connection::open(terminal.device).value();
    const std::vector<Message> messages = samples::messages();
    std::thread sender(
        [&]
        {
            Encoder to_bytes;
            std::mt19937 random(42);
            for (const Message &message : messages)
            {
                // Random bytes plus a header that announces a long frame.
                std::vector<std::uint8_t> data(random() % 20);
                for (std::uint8_t &byte : data)
                {
                    byte = static_cast<std::uint8_t>(random());
                }
                data.insert(data.end(), {0xC8, 62, 0x16});
                const std::vector<std::uint8_t> frame = to_bytes(message);
                data.insert(data.end(), frame.begin(), frame.end());
                EXPECT_TRUE(terminal.write(data));
            }
        });
    for (const Message &expected : messages)
    {
        const Result<Message> message = connection.receive(5s);
        EXPECT_TRUE(message && comparison::equal(*message, expected))
            << to_string(frame_type(expected));
    }
    sender.join();
    EXPECT_EQ(connection.statistics().frames, messages.size());
    EXPECT_GT(connection.statistics().discarded_bytes, 0U);
}

#endif
