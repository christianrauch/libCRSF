#include "parameters.hpp"
#include "samples.hpp"
#include "to_bytes.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <random>
#include <set>

using namespace crsf;

template <class T>
static T
decode(FrameType type, std::vector<std::uint8_t> payload)
{
    Frame frame{Address::FlightController, type, {}, std::move(payload)};
    if (is_extended(type))
    {
        frame.route = Route{};
    }
    return std::get<T>(deserialise(frame).value());
}

static std::vector<std::uint8_t>
encode(const Message &message)
{
    return serialise(message).value().payload;
}

TEST(Messages, SamplesCoverEveryType)
{
    std::set<std::size_t> covered;
    for (const Message &message : samples::messages())
    {
        covered.insert(message.index());
    }
    EXPECT_EQ(covered.size(), std::variant_size_v<Message>);
}

TEST(Messages, RoundTripThroughBytes)
{
    for (const Message &message : samples::messages())
    {
        SCOPED_TRACE(to_string(frame_type(message)));
        const Result<Frame> frame = serialise(message);
        ASSERT_TRUE(frame) << frame.error().message();
        const Result<std::vector<std::uint8_t>> bytes = build_frame(*frame);
        ASSERT_TRUE(bytes) << bytes.error().message();

        FrameParser parser;
        parser.feed(*bytes);
        const std::optional<Frame> parsed = parser.next();
        ASSERT_TRUE(parsed);
        EXPECT_EQ(parsed->route.has_value(), is_extended(parsed->type));
        const Result<Message> received = deserialise(*parsed);
        ASSERT_TRUE(received) << received.error().message();
        EXPECT_EQ(received->index(), message.index());
        EXPECT_EQ(to_bytes(*received), *bytes);
    }
}

TEST(Messages, TruncatedPayloadsNeverCrash)
{
    for (const Message &message : samples::messages())
    {
        Frame frame = serialise(message).value();
        while (!frame.payload.empty())
        {
            frame.payload.pop_back();
            (void)deserialise(frame);
        }
    }
}

TEST(Messages, RandomPayloadsNeverCrash)
{
    std::mt19937 random(1);
    for (int i = 0; i < 200'000; ++i)
    {
        Frame frame{Address::FlightController, static_cast<FrameType>(random() & 0xFF), {}, {}};
        if (is_extended(frame.type))
        {
            frame.route = Route{};
        }
        frame.payload.resize(random() % (max_payload + 1));
        for (std::uint8_t &byte : frame.payload)
        {
            byte = static_cast<std::uint8_t>(random());
        }
        (void)deserialise(frame);
        (void)decode_parameter(frame.payload);
    }
}

// Expected bytes below are derived by hand from the field tables in the
// specification, independently of the serialiser.
TEST(Messages, GpsLayout)
{
    message::Gps gps;
    gps.latitude = 1.6909060;
    gps.longitude = -2e-7;
    gps.groundspeed = 128.6;
    gps.heading = 18;
    gps.altitude = 1314;
    gps.satellites = 0x0B;
    EXPECT_EQ(encode(gps), (std::vector<std::uint8_t>{1, 2, 3, 4, 0xFF, 0xFF, 0xFF, 0xFE, 5, 6, 7,
                                                      8, 9, 10, 11}));
}

TEST(Messages, BatteryLayoutAndOptionalId)
{
    const message::Battery battery = decode<message::Battery>(
        FrameType::Battery, {0x00, 0xA8, 0xFF, 0xFD, 0x12, 0x34, 0x56, 77});
    EXPECT_EQ(battery.voltage, 16.8);
    EXPECT_EQ(battery.current, -0.3);
    EXPECT_EQ(battery.capacity_used, 0x123456U);
    EXPECT_EQ(battery.remaining, 77);
    EXPECT_FALSE(battery.id);
    EXPECT_EQ(decode<message::Battery>(FrameType::Battery, {0, 0, 0, 0, 0, 0, 0, 0, 5}).id, 5);
}

TEST(Messages, SignedRpm)
{
    const message::Rpm rpm =
        decode<message::Rpm>(FrameType::Rpm, {1, 0xFF, 0xFF, 0xFF, 0x00, 0x27, 0x10});
    EXPECT_EQ(rpm.values, (std::vector<std::int32_t>{-1, 10000}));
}

TEST(Messages, RcChannelsLayout)
{
    // Betaflight unit test vector: all channels at their centre of 992.
    const std::vector<std::uint8_t> centred{0xE0, 0x03, 0x1F, 0xF8, 0xC0, 0x07, 0x3E, 0xF0,
                                            0x81, 0x0F, 0x7C, 0xE0, 0x03, 0x1F, 0xF8, 0xC0,
                                            0x07, 0x3E, 0xF0, 0x81, 0x0F, 0x7C};
    EXPECT_EQ(encode(message::RcChannels{}), centred);

    // Channel 1 occupies the 11 least significant bits.
    message::RcChannels first;
    first.channels.fill(880);
    first.channels[0] = 2159.375;
    const std::vector<std::uint8_t> bytes = encode(first);
    EXPECT_EQ(std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + 3),
              (std::vector<std::uint8_t>{0xFF, 0x07, 0x00}));
}

TEST(Messages, RcChannelConversion)
{
    const std::vector<std::pair<double, unsigned>> expected{
        {1500, 992}, {988, 173}, {5000, 2047}, {0, 0}};
    for (const auto &[us, raw] : expected)
    {
        message::RcChannels rc;
        rc.channels[0] = us;
        const std::vector<std::uint8_t> payload = encode(rc);
        EXPECT_EQ(payload[0] | (payload[1] & 7U) << 8, raw);
    }
    for (unsigned raw = 0; raw < 2048; ++raw)
    {
        std::vector<std::uint8_t> payload(22);
        payload[0] = static_cast<std::uint8_t>(raw);
        payload[1] = static_cast<std::uint8_t>(raw >> 8);
        const message::RcChannels rc = decode<message::RcChannels>(FrameType::RcChannels, payload);
        EXPECT_EQ(encode(rc), payload);
        EXPECT_EQ(rc.channels[0] == message::RcChannels::expresslrs_no_value, raw == 2047);
    }
}

TEST(Messages, BaroAltitudePacking)
{
    const std::vector<std::pair<double, unsigned>> expected{
        {0, 10000}, {-1000, 0}, {-5000, 0}, {2276.7, 0x7FFF}, {5000, 0x8000 | 5000}, {1e9, 0xFFFE}};
    for (const auto &[altitude, raw] : expected)
    {
        message::BaroAltitude baro;
        baro.altitude = altitude;
        const std::vector<std::uint8_t> payload = encode(baro);
        EXPECT_EQ(static_cast<unsigned>(payload[0] << 8 | payload[1]), raw);
    }
    EXPECT_EQ(decode<message::BaroAltitude>(FrameType::BaroAltitude, {0x93, 0x88, 0}).altitude,
              5000);

    for (int packed = -127; packed <= 127; ++packed)
    {
        const std::vector<std::uint8_t> payload{0x27, 0x10, static_cast<std::uint8_t>(packed)};
        EXPECT_EQ(encode(decode<message::BaroAltitude>(FrameType::BaroAltitude, payload)), payload);
    }
    // 100 * (exp(0.026 * 20) - 1), from the formula of the specification
    EXPECT_NEAR(
        decode<message::BaroAltitude>(FrameType::BaroAltitude, {0x27, 0x10, 20}).vertical_speed,
        68.2, 0.01);
    message::BaroAltitude falling;
    falling.vertical_speed = -1e5;
    EXPECT_EQ(encode(falling), (std::vector<std::uint8_t>{0x27, 0x10, 0x81}));
}

/// Encodes a message with one value, and checks what is transmitted and read back.
///
/// @param field     field of the message to set
/// @param value     value to set
/// @param position  position of the field in the payload
/// @param size      number of bytes of the field
/// @param expected  integer that is transmitted
/// @param received  value that is read back
template <class M>
static void
expect_transmitted(double M::*field, double value, std::size_t position, std::size_t size,
                   std::int64_t expected, double received)
{
    M message;
    message.*field = value;
    const std::vector<std::uint8_t> payload = encode(message);
    std::vector<std::uint8_t> bytes(size);
    for (std::size_t i = 0; i < size; ++i)
    {
        bytes[i] = static_cast<std::uint8_t>(expected >> (8 * (size - 1 - i)));
    }
    EXPECT_EQ(
        std::vector<std::uint8_t>(payload.begin() + static_cast<std::ptrdiff_t>(position),
                                  payload.begin() + static_cast<std::ptrdiff_t>(position + size)),
        bytes);
    EXPECT_NEAR(decode<M>(M::frame_type, payload).*field, received, 1e-9);
}

/// Like the function above, for values that are transmitted without rounding.
///
/// @param field     field of the message to set
/// @param value     value to set
/// @param position  position of the field in the payload
/// @param size      number of bytes of the field
/// @param expected  integer that is transmitted
template <class M>
static void
expect_transmitted(double M::*field, double value, std::size_t position, std::size_t size,
                   std::int64_t expected)
{
    expect_transmitted(field, value, position, size, expected, value);
}

TEST(Messages, UnitConversionsRoundAndSaturate)
{
    using message::Gps;
    expect_transmitted(&Gps::altitude, -5000, 12, 2, 0, -1000);
    expect_transmitted(&Gps::altitude, 1e6, 12, 2, 65535, 64535);
    expect_transmitted(&Gps::altitude, 12.6, 12, 2, 1013, 13);
    expect_transmitted(&Gps::latitude, std::nan(""), 0, 4, 0, 0);
}

TEST(Messages, UnitsOfTheSpecification)
{
    using namespace crsf::message;
    expect_transmitted(&Gps::latitude, 47.3812345, 0, 4, 473812345);
    expect_transmitted(&Gps::longitude, -15.09, 4, 4, -150900000);
    expect_transmitted(&Gps::groundspeed, 36.5, 8, 2, 365);
    expect_transmitted(&Gps::heading, 270.25, 10, 2, 27025);
    expect_transmitted(&Gps::altitude, 541, 12, 2, 1541);
    expect_transmitted(&GpsHome::latitude, -47.3812345, 0, 4, -473812345);
    expect_transmitted(&GpsHome::longitude, 15.09, 4, 4, 150900000);
    expect_transmitted(&GpsHome::altitude, -20, 8, 2, 980);
    expect_transmitted(&GpsExtended::track_accuracy, 1.5, 9, 2, 15);
    expect_transmitted(&GpsExtended::hdop, 0.8, 18, 1, 8);
    expect_transmitted(&GpsExtended::vdop, 1.2, 19, 1, 12);
    expect_transmitted(&Battery::voltage, 16.8, 0, 2, 168);
    expect_transmitted(&Battery::current, -0.3, 2, 2, -3);
    expect_transmitted(&Airspeed::speed, 100.1, 0, 2, 1001);
    expect_transmitted(&Barometer::temperature, -5.12, 4, 4, -512);
    expect_transmitted(&Magnetometer::x, 100, 0, 2, 300);
    expect_transmitted(&Magnetometer::y, -200, 2, 2, -600);
    expect_transmitted(&Magnetometer::z, 1, 4, 2, 3);
    expect_transmitted(&AccelGyro::gyro_x, 2000, 4, 2, 32767);
    expect_transmitted(&AccelGyro::gyro_y, -2000, 6, 2, -32767);
    expect_transmitted(&AccelGyro::gyro_z, 0, 8, 2, 0);
    expect_transmitted(&AccelGyro::acc_x, 16, 10, 2, 32767);
    expect_transmitted(&AccelGyro::acc_y, -16, 12, 2, -32767);
    expect_transmitted(&AccelGyro::acc_z, 0, 14, 2, 0);
    expect_transmitted(&AccelGyro::gyro_temperature, 42.1, 16, 2, 4210);
    expect_transmitted(&LinkStatisticsTx::fps, 150, 5, 1, 15);
    expect_transmitted(&TimingCorrection::update_interval, 4000, 1, 4, 40000);
    expect_transmitted(&TimingCorrection::offset, -123.4, 5, 4, -1234);
    expect_transmitted(&Attitude::pitch, 0.5, 0, 2, 5000);
    expect_transmitted(&Attitude::roll, -3.1415, 2, 2, -31415);
    expect_transmitted(&Attitude::yaw, 1, 4, 2, 10000);
    expect_transmitted(&Attitude::yaw, 1.5 * std::numbers::pi, 4, 2, -15708, -1.5708); // wrapped

    Temperature temperature;
    temperature.values = {-5.5};
    EXPECT_EQ(encode(temperature), (std::vector<std::uint8_t>{0, 0xFF, 0xC9}));
}

TEST(Messages, ScaledValuesSurviveForwarding)
{
    for (unsigned raw = 0; raw <= 0xFFFF; ++raw)
    {
        std::vector<std::uint8_t> payload(18);
        for (std::size_t i = 0; i < payload.size(); i += 2)
        {
            payload[i] = static_cast<std::uint8_t>(raw >> 8);
            payload[i + 1] = static_cast<std::uint8_t>(raw);
        }
        ASSERT_EQ(encode(decode<message::AccelGyro>(FrameType::AccelGyro, payload)), payload);
        const std::vector<std::uint8_t> gps(payload.begin(), payload.begin() + 15);
        ASSERT_EQ(encode(decode<message::Gps>(FrameType::Gps, gps)), gps);
    }
}

TEST(Messages, SignalStrengthIsTransmittedWithoutSign)
{
    message::LinkStatistics link;
    link.up_rssi_ant1 = -50;
    link.up_rssi_ant2 = -255;
    link.down_rssi = -70;
    EXPECT_EQ(encode(link), (std::vector<std::uint8_t>{50, 255, 0, 0, 0, 0, 0, 70, 0, 0}));
    for (const std::int16_t invalid : {std::int16_t{1}, std::int16_t{-256}})
    {
        link.down_rssi = invalid;
        EXPECT_EQ(serialise(link).error(), Errc::invalid_value);
    }
}

TEST(Messages, IgnoresUnknownTrailingFields)
{
    EXPECT_EQ(decode<message::Variometer>(FrameType::Variometer, {0, 100, 1, 2, 3}).vertical_speed,
              100);
}

TEST(Messages, RejectsShortPayloads)
{
    EXPECT_EQ(
        deserialise({Address::FlightController, FrameType::Gps, {}, std::vector<std::uint8_t>(14)})
            .error(),
        Errc::malformed_payload);
    EXPECT_EQ(deserialise({Address::FlightController, FrameType::LinkStatistics, {}, {}}).error(),
              Errc::malformed_payload);
}

TEST(Messages, RejectsValuesThatDoNotFit)
{
    message::Battery battery;
    battery.capacity_used = 1U << 24;
    EXPECT_EQ(serialise(battery).error(), Errc::invalid_value);
    EXPECT_EQ(serialise(message::Rpm{}).error(), Errc::invalid_value);
    message::LinkStatisticsRx link;
    link.active_antenna = std::uint8_t{1}; // without the preceding optional field
    EXPECT_EQ(serialise(link).error(), Errc::invalid_value);
    message::EspNow esp;
    esp.lap_time_1 = std::string(16, 'x');
    EXPECT_EQ(serialise(esp).error(), Errc::invalid_value);
    message::FlightMode mode;
    mode.mode = std::string(60, 'x');
    EXPECT_EQ(build_frame(serialise(mode).value()).error(), Errc::payload_too_large);
}

TEST(Messages, RouteOfRawMessagesMustFitTheFrameType)
{
    EXPECT_TRUE(
        serialise(message::Raw{Address::FlightController, FrameType::Remote, Route{}, {1}}));
    EXPECT_TRUE(serialise(message::Raw{Address::FlightController, FrameType::Gps, {}, {1}}));
    EXPECT_EQ(
        serialise(message::Raw{Address::FlightController, FrameType::Gps, Route{}, {1}}).error(),
        Errc::invalid_value);
}

TEST(Messages, RawMessagesContainTheFirstByte)
{
    // Restarts an ExpressLRS receiver into the bootloader.
    EXPECT_EQ(to_bytes(message::Raw{Address::Receiver, FrameType::Command, {}, {'b', 'l'}}),
              (std::vector<std::uint8_t>{0xEC, 0x04, 0x32, 'b', 'l', 0x0A}));

    const Message received =
        deserialise({Address::Receiver, static_cast<FrameType>(0x27), {}, {1}}).value();
    EXPECT_EQ(std::get<message::Raw>(received).sync, Address::Receiver);
}

TEST(Messages, RouteOfReceivedFramesMustFitTheFrameType)
{
    const Address sync = Address::FlightController;
    EXPECT_EQ(deserialise({sync, FrameType::ParameterRead, {}, {1, 0}}).error(),
              Errc::malformed_payload);
    EXPECT_EQ(deserialise({sync, FrameType::Heartbeat, Route{}, {0, 0xC8}}).error(),
              Errc::malformed_payload);
}

TEST(Messages, ReceivedMessagesContainTheRoute)
{
    const message::ParameterRead sent{{{Address::Receiver, Address::RemoteControl}}, 1, 0};
    const Message received = deserialise(serialise(sent).value()).value();
    const Route route = std::get<message::ParameterRead>(received).route;
    EXPECT_EQ(route.destination, Address::Receiver);
    EXPECT_EQ(route.origin, Address::RemoteControl);
}

TEST(Messages, MavlinkEnvelopeNibbles)
{
    message::MavlinkEnvelope envelope;
    envelope.last_chunk = 2;
    envelope.current_chunk = 1;
    envelope.data = {9};
    EXPECT_EQ(encode(envelope), (std::vector<std::uint8_t>{0x21, 1, 9}));
}
