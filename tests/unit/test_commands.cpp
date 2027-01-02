#include "samples.hpp"
#include "to_bytes.hpp"

#include <gtest/gtest.h>

#include <set>

using namespace crsf;

TEST(Commands, SamplesCoverEveryType)
{
    std::set<std::size_t> covered;
    for (const command::Command &command : samples::commands())
    {
        covered.insert(command.index());
    }
    EXPECT_EQ(covered.size(), std::variant_size_v<command::Command>);
}

TEST(Commands, MatchesExamplesOfTheSpecification)
{
    constexpr Route route{Address::Transmitter, Address::WifiReceiver};
    const auto encode = [&](command::Command command)
    { return to_bytes(message::Command{{route}, std::move(command)}); };
    EXPECT_EQ(encode(command::EnableWifiRc{}),
              (std::vector<std::uint8_t>{0xC8, 0x07, 0x32, 0xEE, 0x13, 0x13, 0x01, 0x66, 0x06}));
    EXPECT_EQ(encode(command::DisableWifiRc{}),
              (std::vector<std::uint8_t>{0xC8, 0x07, 0x32, 0xEE, 0x13, 0x13, 0x02, 0x12, 0x8E}));
}

TEST(Commands, InnerCrcCoversPayloadAndRoute)
{
    const message::Command message{
        {{Address::Receiver, Address::RemoteControl}},
        command::FactoryReset{},
    };
    const Frame frame = serialise(message).value();

    Frame wrong_route = frame;
    wrong_route.route->destination = Address::Transmitter;
    EXPECT_EQ(deserialise(wrong_route).error(), Errc::command_crc_mismatch);
    Frame wrong_payload = frame;
    wrong_payload.payload[1] ^= 1;
    EXPECT_EQ(deserialise(wrong_payload).error(), Errc::command_crc_mismatch);
}

TEST(Commands, HsvBitLayout)
{
    message::Command message;
    command::LedColour led;
    led.colour = {0x1FF, 0, 0};
    message.command = led;
    const std::vector<std::uint8_t> payload = serialise(message).value().payload;
    // 9 bits hue, 7 bits saturation, 8 bits value, most significant first.
    EXPECT_EQ(std::vector<std::uint8_t>(payload.begin(), payload.end() - 1),
              (std::vector<std::uint8_t>{0x09, 0x02, 0xFF, 0x80, 0x00}));
}

TEST(Commands, RejectsInvalidBitFields)
{
    message::Command message;
    command::VtxPitModeOnPowerUp pit;
    pit.pitmode_control = 4;
    message.command = pit;
    EXPECT_EQ(serialise(message).error(), Errc::invalid_value);
}
