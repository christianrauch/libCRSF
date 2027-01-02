#include "crsf/messages_elrs.hpp"
#include "to_bytes.hpp"

#include <gtest/gtest.h>

using namespace crsf;

/// @param bytes  a complete frame
/// @return the bytes without the CRC at the end
static std::vector<std::uint8_t>
without_crc(std::vector<std::uint8_t> bytes)
{
    bytes.pop_back();
    return bytes;
}

TEST(MessagesElrs, Commands)
{
    EXPECT_EQ(without_crc(to_bytes(message::elrs::Bootloader())),
              (std::vector<std::uint8_t>{0xEC, 4, 0x32, 'b', 'l'}));
    EXPECT_EQ(without_crc(to_bytes(message::elrs::Bind())),
              (std::vector<std::uint8_t>{0xEC, 4, 0x32, 'b', 'd'}));
    EXPECT_EQ(without_crc(to_bytes(message::elrs::SetModelId(7))),
              (std::vector<std::uint8_t>{0xEC, 5, 0x32, 'm', 'm', 7}));
}

TEST(MessagesElrs, Status)
{
    EXPECT_EQ(without_crc(to_bytes(message::elrs::StatusRequest())),
              (std::vector<std::uint8_t>{0xC8, 6, 0x2D, 0xEE, 0xC8, 0, 0}));

    message::Raw raw{
        Address::FlightController,
        message::elrs::Status::frame_type,
        {},
        {3, 0x01, 0xF4, 0x09, 'H', 'i', 0},
    };
    const message::elrs::Status status(raw);
    ASSERT_TRUE(status.is_valid());
    EXPECT_EQ(status.bad_packets(), 3);
    EXPECT_EQ(status.good_packets(), 500);
    EXPECT_TRUE(status.connected());
    EXPECT_TRUE(status.armed());
    EXPECT_EQ(status.warning(), "Hi");

    raw.payload.resize(4);
    EXPECT_FALSE(message::elrs::Status(raw).is_valid());
}

TEST(MessagesElrs, BindingId)
{
    EXPECT_EQ(message::elrs::BindingIdRequest(Address::Receiver).data,
              (std::vector<std::uint8_t>{1, 0x2D, 0, 0x2C}));

    message::MspResponse received;
    received.data = {7, 0x2D, 0, 1, 2, 3, 4, 5, 6, 0x2D};
    const message::elrs::BindingIdResponse response(received);
    ASSERT_TRUE(response.is_valid());
    EXPECT_EQ(response.id(), (std::array<std::uint8_t, 6>{1, 2, 3, 4, 5, 6}));

    received.data[2] = 1; // another setting
    EXPECT_FALSE(message::elrs::BindingIdResponse(received).is_valid());
}
