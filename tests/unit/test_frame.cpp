#include "crc.hpp"
#include "frame.hpp"

#include <gtest/gtest.h>

#include <string_view>

using namespace crsf;

constexpr std::string_view check_text = "123456789";
const std::vector<std::uint8_t> check_data(check_text.begin(), check_text.end());

static Frame
attitude_frame(std::uint8_t seed)
{
    return {Address::FlightController, FrameType::Attitude, {}, {seed, 2, 3, 4, 5, 6}};
}

/// Parses data that arrives in pieces.
///
/// @param parser  parser to use
/// @param data    received bytes
/// @param chunk   number of bytes in each piece
/// @return the wire representation of each frame that was found
static std::vector<std::vector<std::uint8_t>>
parse(FrameParser &parser, const std::vector<std::uint8_t> &data, std::size_t chunk)
{
    std::vector<std::vector<std::uint8_t>> frames;
    for (std::size_t i = 0; i < data.size(); i += chunk)
    {
        parser.feed(std::span(data).subspan(i, std::min(chunk, data.size() - i)));
        while (std::optional<Frame> frame = parser.next())
        {
            frames.push_back(build_frame(*frame).value());
        }
    }
    return frames;
}

static void
append(std::vector<std::uint8_t> &out, const std::vector<std::uint8_t> &more)
{
    out.insert(out.end(), more.begin(), more.end());
}

TEST(Crc, MatchesTablesOfTheSpecification)
{
    EXPECT_EQ(crc8<0xD5>(std::vector<std::uint8_t>{0x01}), 0xD5);
    EXPECT_EQ(crc8<0xD5>(std::vector<std::uint8_t>{0x0F}), 0x7D);
    EXPECT_EQ(crc8<0xD5>(std::vector<std::uint8_t>{0xFF}), 0xF9);
    EXPECT_EQ(crc8<0xBA>(std::vector<std::uint8_t>{0x01}), 0xBA);
    EXPECT_EQ(crc8<0xBA>(std::vector<std::uint8_t>{0x0F}), 0x1E);
    EXPECT_EQ(crc8<0xBA>(std::vector<std::uint8_t>{0xFF}), 0x44);
    EXPECT_EQ(crc8<0xD5>(check_data), 0xBC); // published CRC-8/DVB-S2 check value
}

TEST(Frame, BuildsShortAndExtendedHeaders)
{
    const Result<std::vector<std::uint8_t>> broadcast =
        build_frame({Address::FlightController, FrameType::Variometer, {}, {0x01, 0x02}});
    ASSERT_TRUE(broadcast);
    EXPECT_EQ(std::vector<std::uint8_t>(broadcast->begin(), broadcast->end() - 1),
              (std::vector<std::uint8_t>{0xC8, 4, 0x07, 1, 2}));

    const Result<std::vector<std::uint8_t>> extended = build_frame({
        Address::FlightController,
        FrameType::ParameterPing,
        Route{Address::Broadcast, Address::RemoteControl},
        {},
    });
    ASSERT_TRUE(extended);
    EXPECT_EQ(std::vector<std::uint8_t>(extended->begin(), extended->end() - 1),
              (std::vector<std::uint8_t>{0xC8, 4, 0x28, 0x00, 0xEA}));
}

TEST(Frame, EnforcesMaximumSize)
{
    EXPECT_EQ(
        build_frame(
            {Address::FlightController, FrameType::Voltages, {}, std::vector<std::uint8_t>(60)})
            ->size(),
        64U);
    EXPECT_EQ(
        build_frame(
            {Address::FlightController, FrameType::Voltages, {}, std::vector<std::uint8_t>(61)})
            .error(),
        Errc::payload_too_large);
    EXPECT_EQ(build_frame({
                              Address::FlightController,
                              FrameType::DeviceInfo,
                              Route{},
                              std::vector<std::uint8_t>(58),
                          })
                  ->size(),
              64U);
    EXPECT_EQ(build_frame({
                              Address::FlightController,
                              FrameType::DeviceInfo,
                              Route{},
                              std::vector<std::uint8_t>(59),
                          })
                  .error(),
              Errc::payload_too_large);
}

TEST(FrameParser, HandlesAnyFragmentation)
{
    std::vector<std::uint8_t> stream;
    std::vector<std::vector<std::uint8_t>> expected;
    for (std::uint8_t i = 0; i < 10; ++i)
    {
        expected.push_back(*build_frame(attitude_frame(i)));
        expected.push_back(*build_frame({
            Address::FlightController,
            FrameType::ParameterRead,
            Route{Address::Receiver, Address::FlightController},
            {i, 0},
        }));
    }
    for (const std::vector<std::uint8_t> &frame : expected)
    {
        append(stream, frame);
    }

    for (std::size_t chunk = 1; chunk <= stream.size(); ++chunk)
    {
        FrameParser parser;
        EXPECT_EQ(parse(parser, stream, chunk), expected) << "chunk size " << chunk;
        EXPECT_EQ(parser.statistics().discarded_bytes, 0U);
    }
}

TEST(FrameParser, DetectsEverySingleByteCorruption)
{
    const std::vector<std::uint8_t> good = *build_frame(attitude_frame(1));
    for (std::size_t i = 2; i < good.size(); ++i)
    { // type to CRC
        std::vector<std::uint8_t> bad = good;
        bad[i] ^= 0x10;
        FrameParser parser;
        EXPECT_TRUE(parse(parser, bad, bad.size()).empty()) << "byte " << i;
        EXPECT_GE(parser.statistics().crc_errors, 1U);
    }
}

TEST(FrameParser, ResynchronisesAfterCorruptionAndNoise)
{
    std::vector<std::uint8_t> corrupted = *build_frame(attitude_frame(1));
    corrupted[4] ^= 0xFF;
    std::vector<std::uint8_t> stream{0xFF, 0x55, 0xC8, 0x01, 0xC8, 0x3F, 0xC8}; // invalid lengths
    append(stream, *build_frame(attitude_frame(2)));
    append(stream, corrupted);
    append(stream, *build_frame(attitude_frame(3)));
    append(stream, *build_frame(attitude_frame(4)));

    for (const std::size_t chunk : {std::size_t{1}, stream.size()})
    {
        FrameParser parser;
        EXPECT_EQ(parse(parser, stream, chunk), (std::vector{
                                                    *build_frame(attitude_frame(2)),
                                                    *build_frame(attitude_frame(3)),
                                                    *build_frame(attitude_frame(4)),
                                                }));
    }
}

TEST(FrameParser, FindsFrameBehindFalseHeader)
{
    std::vector<std::uint8_t> stream{0xC8, 62}; // announces more data than will arrive
    append(stream, *build_frame(attitude_frame(1)));
    FrameParser parser;
    parser.feed(stream);
    EXPECT_FALSE(parser.next());
    parser.discard_byte();
    const std::optional<Frame> frame = parser.next();
    ASSERT_TRUE(frame);
    EXPECT_EQ(build_frame(*frame), build_frame(attitude_frame(1)));
}

TEST(FrameParser, AcceptsKnownAddressesAsFirstByte)
{
    for (unsigned value = 0; value <= 0xFF; ++value)
    {
        Frame frame = attitude_frame(1);
        frame.sync = static_cast<Address>(value);
        FrameParser parser;
        const std::vector<std::uint8_t> bytes = *build_frame(frame);
        parser.feed(bytes);
        const std::optional<Frame> parsed = parser.next();
        const bool known = to_string(frame.sync) != "unknown";
        EXPECT_EQ(parsed && *build_frame(*parsed) == bytes, known) << value;
    }
}

TEST(FrameParser, RejectsExtendedFrameWithoutAddresses)
{
    const std::vector<std::uint8_t> body{0x28};
    FrameParser parser;
    parser.feed(std::vector<std::uint8_t>{0xC8, 2, 0x28, crc8<0xD5>(body)});
    EXPECT_FALSE(parser.next());
    EXPECT_EQ(parser.statistics().frames, 0U);
}
