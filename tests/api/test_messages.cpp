#include "crsf/crsf.hpp"

#include <gtest/gtest.h>

using namespace crsf;

TEST(Messages, Names)
{
    EXPECT_EQ(to_string(Address::Receiver), "Receiver");
    EXPECT_EQ(to_string(static_cast<Address>(0x20)), "unknown");
    EXPECT_EQ(to_string(static_cast<FrameType>(0x27)), "unknown");
    EXPECT_NE(to_string(FrameType::Gps), to_string(FrameType::Battery));
}

TEST(Messages, FrameTypes)
{
    EXPECT_EQ(frame_type(message::Gps{}), FrameType::Gps);
    EXPECT_EQ(frame_type(message::Raw{Address::FlightController, FrameType::Battery, {}, {}}),
              FrameType::Battery);
}

TEST(Messages, Errors)
{
    const std::error_code error = Errc::timeout;
    EXPECT_EQ(error.category(), error_category());
    EXPECT_NE(error.message(), std::error_code(Errc::no_device).message());
}

TEST(Messages, TransmitPower)
{
    message::LinkStatistics link;
    link.up_rf_power = 3;
    EXPECT_EQ(link.up_rf_power_mw(), 100U);
    link.up_rf_power = 9;
    EXPECT_FALSE(link.up_rf_power_mw());
    message::LinkStatisticsRepeater repeater;
    repeater.up_rf_power = 8;
    EXPECT_EQ(repeater.up_rf_power_mw(), 50U);
    EXPECT_EQ(repeater.expresslrs_packet_rate()->name, "25Hz");
}

TEST(Messages, ExpressLrsPacketRate)
{
    const auto packet_rate = [](std::uint8_t rf_profile)
    {
        message::LinkStatistics link;
        link.rf_profile = rf_profile;
        return link.expresslrs_packet_rate();
    };
    EXPECT_EQ(packet_rate(0)->name, "25Hz");
    EXPECT_EQ(packet_rate(11)->name, "K1000 Full");
    EXPECT_FALSE(packet_rate(12));
    EXPECT_FALSE(packet_rate(19));
    EXPECT_EQ(packet_rate(27)->name, "250Hz");
    EXPECT_EQ(packet_rate(27)->band, "2.4 GHz");
    EXPECT_FALSE(packet_rate(27)->full_resolution);
    EXPECT_TRUE(packet_rate(28)->full_resolution);
    EXPECT_EQ(packet_rate(36)->name, "K1000");
    EXPECT_FALSE(packet_rate(37));
    EXPECT_TRUE(packet_rate(100)->full_resolution);
    EXPECT_EQ(packet_rate(101)->name, "X150");
    EXPECT_FALSE(packet_rate(102));
}
