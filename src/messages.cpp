#include "messages.hpp"

#include "codec_helpers.hpp"
#include "commands.hpp"
#include "reader.hpp"
#include "writer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace crsf
{
namespace
{

/// Reads or writes a signal strength, which is transmitted without its sign.
///
/// @param ar    Reader or Writer
/// @param rssi  value in dBm; values outside of -255 to 0 are an error
template <class Ar>
void
rssi_codec(Ar &ar, Ref<Ar, std::int16_t> rssi)
{
    std::uint8_t raw = 0;
    if constexpr (!Ar::reading)
    {
        ar.check(rssi >= -255 && rssi <= 0);
        raw = static_cast<std::uint8_t>(-rssi);
    }
    ar(raw);
    if constexpr (Ar::reading)
    {
        rssi = static_cast<std::int16_t>(-raw);
    }
}

/// Reads or writes the optional trailing fields for the second antenna.
///
/// @param ar  Reader or Writer
/// @param m   message with the fields
template <class Ar, class M>
void
second_antenna(Ar &ar, M &m)
{
    if constexpr (Ar::reading)
    {
        m.rssi_ant2.reset();
        if (ar.remaining() > 0)
        {
            rssi_codec(ar, m.rssi_ant2.emplace());
        }
    }
    else if (m.rssi_ant2)
    {
        rssi_codec(ar, *m.rssi_ant2);
    }
    else
    {
        ar.check(!m.active_antenna); // a field cannot follow an absent one
    }
    ar.optional(m.active_antenna);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Gps> m)
{
    scaled<std::int32_t>(ar, m.latitude, 1e7);
    scaled<std::int32_t>(ar, m.longitude, 1e7);
    scaled<std::uint16_t>(ar, m.groundspeed, 10);
    scaled<std::uint16_t>(ar, m.heading, 100);
    scaled<std::uint16_t>(ar, m.altitude, 1, 1000);
    ar(m.satellites);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::GpsTime> m)
{
    ar(m.year, m.month, m.day, m.hour, m.minute, m.second, m.millisecond);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::GpsExtended> m)
{
    ar(m.fix_type, m.north_speed, m.east_speed, m.vertical_speed, m.speed_accuracy);
    scaled<std::int16_t>(ar, m.track_accuracy, 10);
    ar(m.altitude_ellipsoid, m.horizontal_accuracy, m.vertical_accuracy, m.reserved);
    scaled<std::uint8_t>(ar, m.hdop, 10);
    scaled<std::uint8_t>(ar, m.vdop, 10);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Variometer> m)
{
    ar(m.vertical_speed);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Battery> m)
{
    scaled<std::int16_t>(ar, m.voltage, 10);
    scaled<std::int16_t>(ar, m.current, 10);
    ar.u24(m.capacity_used);
    ar(m.remaining);
    ar.optional(m.id);
}

/// The altitude is transmitted in dm with an offset, or in m if bit 15 is set, and
/// the vertical speed on a logarithmic scale.
///
/// @param ar  Reader or Writer
/// @param m   message to read or write
template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::BaroAltitude> m)
{
    constexpr int offset_dm = 10000;
    constexpr double linearity = 100;
    constexpr double range = 0.026;
    std::uint16_t altitude = 0;
    std::int8_t vertical_speed = 0;
    if constexpr (!Ar::reading)
    {
        constexpr int threshold_dm = 0x8000 - offset_dm; // switch from dm to m resolution
        constexpr int max_dm = 0x7FFE * 10 - 5;          // 0xFFFF is invalid in OpenTX
        const std::int32_t dm = to_raw<std::int32_t>(m.altitude * 10);
        if (dm < -offset_dm)
        {
            altitude = 0;
        }
        else if (dm > max_dm)
        {
            altitude = 0xFFFE;
        }
        else if (dm < threshold_dm)
        {
            altitude = static_cast<std::uint16_t>(dm + offset_dm);
        }
        else
        {
            altitude = static_cast<std::uint16_t>((dm + 5) / 10 | 0x8000);
        }

        // Unlike the specification's sample code this rounds instead of truncating.
        const double steps = std::log1p(std::abs(m.vertical_speed) / linearity) / range;
        vertical_speed =
            to_raw<std::int8_t>(std::copysign(std::min(steps, 127.0), m.vertical_speed));
    }
    ar(altitude, vertical_speed);
    if constexpr (Ar::reading)
    {
        m.altitude = altitude & 0x8000 ? altitude & 0x7FFF : (altitude - offset_dm) / 10.0;
        m.vertical_speed =
            std::copysign(std::expm1(std::abs(vertical_speed) * range) * linearity, vertical_speed);
    }
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Airspeed> m)
{
    scaled<std::uint16_t>(ar, m.speed, 10);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Heartbeat> m)
{
    ar(m.origin_address);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Rpm> m)
{
    ar(m.source_id);
    ar.list(m.values, 3, [&ar](Ref<Ar, std::int32_t> v) { ar.i24(v); });
    ar.check(!m.values.empty() && m.values.size() <= message::Rpm::max_values);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Temperature> m)
{
    ar(m.source_id);
    ar.list(m.values, 2, [&ar](Ref<Ar, double> v) { scaled<std::int16_t>(ar, v, 10); });
    ar.check(m.values.size() <= message::Temperature::max_values);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Voltages> m)
{
    ar(m.source_id);
    ar.list(m.values, 2, [&ar](Ref<Ar, std::uint16_t> v) { ar(v); });
    ar.check(m.values.size() <= message::Voltages::max_values);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::VtxTelemetry> m)
{
    ar(m.origin, m.power_dbm, m.frequency_mhz);
    pit_mode(ar, m);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Barometer> m)
{
    ar(m.pressure);
    scaled<std::int32_t>(ar, m.temperature, 100);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Magnetometer> m)
{
    scaled<std::int16_t>(ar, m.x, 3);
    scaled<std::int16_t>(ar, m.y, 3);
    scaled<std::int16_t>(ar, m.z, 3);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::AccelGyro> m)
{
    constexpr double gyro_factor = 32767 / 2000.0;
    constexpr double acc_factor = 32767 / 16.0;
    ar(m.sample_time);
    scaled<std::int16_t>(ar, m.gyro_x, gyro_factor);
    scaled<std::int16_t>(ar, m.gyro_y, gyro_factor);
    scaled<std::int16_t>(ar, m.gyro_z, gyro_factor);
    scaled<std::int16_t>(ar, m.acc_x, acc_factor);
    scaled<std::int16_t>(ar, m.acc_y, acc_factor);
    scaled<std::int16_t>(ar, m.acc_z, acc_factor);
    scaled<std::int16_t>(ar, m.gyro_temperature, 100);
}

template <class Ar, class M>
    requires requires(M &m) { m.up_rssi_ant1; }
void
codec(Ar &ar, M &m)
{
    rssi_codec(ar, m.up_rssi_ant1);
    rssi_codec(ar, m.up_rssi_ant2);
    ar(m.up_link_quality, m.up_snr, m.active_antenna, m.rf_profile, m.up_rf_power);
    rssi_codec(ar, m.down_rssi);
    ar(m.down_link_quality, m.down_snr);
}

/// Channels have 11 bits each, starting at the least significant bit.
///
/// @param ar  Reader or Writer
/// @param m   message to read or write
template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::RcChannels> m)
{
    std::uint32_t bits = 0;
    unsigned count = 0;
    for (Ref<Ar, double> channel : m.channels)
    {
        if constexpr (Ar::reading)
        {
            for (; count < 11; count += 8)
            {
                std::uint8_t byte = 0;
                ar(byte);
                bits |= std::uint32_t{byte} << count;
            }
            channel = (bits & 0x7FF) * 0.625 + 880;
            bits >>= 11;
            count -= 11;
        }
        else
        {
            const std::uint16_t raw = to_raw<std::uint16_t>((channel - 880) / 0.625);
            bits |= std::uint32_t{std::min<std::uint16_t>(raw, 0x7FF)} << count;
            count += 11;
            for (; count >= 8; count -= 8, bits >>= 8)
            {
                ar(static_cast<std::uint8_t>(bits));
            }
        }
    }
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::LinkStatisticsRx> m)
{
    rssi_codec(ar, m.rssi);
    ar(m.rssi_percent, m.link_quality, m.snr, m.rf_power_dbm);
    second_antenna(ar, m);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::LinkStatisticsTx> m)
{
    rssi_codec(ar, m.rssi);
    ar(m.rssi_percent, m.link_quality, m.snr, m.rf_power_dbm);
    scaled<std::uint8_t>(ar, m.fps, 0.1);
    second_antenna(ar, m);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Attitude> m)
{
    const auto angle = [&ar](Ref<Ar, double> value)
    {
        if constexpr (Ar::reading)
        {
            scaled<std::int16_t>(ar, value, 1e4);
        }
        else
        {
            scaled<std::int16_t>(ar, std::remainder(value, 2 * std::numbers::pi), 1e4);
        }
    };
    angle(m.pitch);
    angle(m.roll);
    angle(m.yaw);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::MavlinkFc> m)
{
    ar(m.airspeed, m.base_mode, m.custom_mode, m.autopilot_type, m.firmware_type);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::FlightMode> m)
{
    ar.tail_string(m.mode);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::EspNow> m)
{
    ar(m.seat_position, m.current_lap);
    ar.fixed_string(m.lap_time_1, 15);
    ar.fixed_string(m.lap_time_2, 15);
    ar.fixed_string(m.free_text, 20);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::GpsHome> m)
{
    scaled<std::int32_t>(ar, m.latitude, 1e7);
    scaled<std::int32_t>(ar, m.longitude, 1e7);
    scaled<std::uint16_t>(ar, m.altitude, 1, 1000);
}

template <class Ar>
void
codec(Ar &, Ref<Ar, message::ParameterPing>)
{
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::DeviceInfo> m)
{
    ar.string(m.name);
    ar(m.serial_number, m.hardware_id, m.firmware_id, m.parameters_total, m.parameter_version);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::ParameterEntry> m)
{
    ar(m.number, m.chunks_remaining);
    ar.rest(m.data);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::ParameterRead> m)
{
    ar(m.number, m.chunk);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::ParameterWrite> m)
{
    ar(m.number);
    ar.rest(m.data);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Logging> m)
{
    ar(m.log_type, m.timestamp);
    ar.list(m.parameters, 4, [&ar](Ref<Ar, std::uint32_t> v) { ar(v); });
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::TimingCorrection> m)
{
    ar.tag(0x10);
    scaled<std::uint32_t>(ar, m.update_interval, 10);
    scaled<std::int32_t>(ar, m.offset, 10);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::GamePoints> m)
{
    ar.tag(0x01);
    ar(m.points);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::GameCommand> m)
{
    ar.tag(0x02);
    ar(m.code);
}

template <class Ar, class M>
    requires requires(M &m) { m.sequence; }
void
codec(Ar &ar, M &m)
{
    std::uint8_t status = 0;
    if constexpr (!Ar::reading)
    {
        ar.check(m.sequence < 16 && m.version < 4);
        status = static_cast<std::uint8_t>(m.sequence | (m.start ? 0x10 : 0) | m.version << 5 |
                                           (m.error ? 0x80 : 0));
    }
    ar(status);
    if constexpr (Ar::reading)
    {
        m.sequence = status & 0x0F;
        m.start = status >> 4 & 1;
        m.version = status >> 5 & 0x03;
        m.error = status >> 7;
    }
    ar.rest(m.data);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::ArduPilotSingle> m)
{
    ar.tag(0xF0);
    ar(m.packet.app_id, m.packet.data);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::ArduPilotStatusText> m)
{
    ar.tag(0xF1);
    ar(m.severity);
    ar.tail_string(m.text);
    if constexpr (!Ar::reading)
    {
        ar.check(m.text.size() < 50);
    }
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::ArduPilotMulti> m)
{
    ar.tag(0xF2);
    std::uint8_t size = static_cast<std::uint8_t>(m.packets.size());
    ar(size);
    ar.list(m.packets, 6, [&ar](Ref<Ar, message::ArduPilotPacket> p) { ar(p.app_id, p.data); });
    if constexpr (Ar::reading)
    {
        ar.check(m.packets.size() >= size);
        m.packets.resize(std::min<std::size_t>(size, m.packets.size()));
    }
    ar.check(m.packets.size() <= 9);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::MlrsToModule> m)
{
    ar.tag(0x4F); // mBridge sync bytes
    ar.tag(0x57);
    ar(m.command);
    ar.rest(m.data);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::MlrsToRemote> m)
{
    ar(m.command);
    ar.rest(m.data);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::Rotorflight> m)
{
    ar.rest(m.data);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::MavlinkEnvelope> m)
{
    std::uint8_t chunks = 0;
    std::uint8_t size = static_cast<std::uint8_t>(m.data.size());
    if constexpr (!Ar::reading)
    {
        ar.check(m.last_chunk < 16 && m.current_chunk <= m.last_chunk &&
                 m.data.size() <= message::MavlinkEnvelope::max_chunk);
        chunks = static_cast<std::uint8_t>(m.last_chunk << 4 | m.current_chunk);
    }
    ar(chunks, size);
    ar.rest(m.data);
    if constexpr (Ar::reading)
    {
        m.last_chunk = chunks >> 4;
        m.current_chunk = chunks & 0x0F;
        ar.check(m.data.size() >= size);
        m.data.resize(std::min<std::size_t>(size, m.data.size()));
    }
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, message::MavlinkSysStatus> m)
{
    ar(m.present, m.enabled, m.health);
}

/// Tries all message types with the frame's type. Several may share one frame
/// type and differ in a sub type byte, for which the codec checks.
///
/// @param frame  frame to decode
/// @return the message, which is a message::Raw if no type matches, or
///         Errc::malformed_payload
Result<Message>
decode_known(const Frame &frame)
{
    Result<Message> result;
    const auto decode = [&]<class T>()
    {
        if constexpr (!std::same_as<T, message::Raw> && !std::same_as<T, message::Command>)
        {
            constexpr bool routed = requires(T &m) { m.route; };
            static_assert(routed == is_extended(T::frame_type));
            if (T::frame_type != frame.type)
            {
                return false;
            }
            Reader ar(frame.payload);
            T message;
            if constexpr (routed)
            {
                message.route = *frame.route;
            }
            codec(ar, message);
            if (ar.unsupported())
            {
                return false;
            }
            if (ar.ok())
            {
                result = std::move(message);
            }
            else
            {
                result = std::unexpected(Errc::malformed_payload);
            }
            return true;
        }
        return false;
    };
    if (!find_type<Message>(decode))
    {
        result = message::Raw{frame.sync, frame.type, frame.route, frame.payload};
    }
    return result;
}

} // namespace

std::string_view
to_string(FrameType type)
{
    switch (type)
    {
    case FrameType::Gps:
        return "Gps";
    case FrameType::GpsTime:
        return "GpsTime";
    case FrameType::GpsExtended:
        return "GpsExtended";
    case FrameType::Variometer:
        return "Variometer";
    case FrameType::Battery:
        return "Battery";
    case FrameType::BaroAltitude:
        return "BaroAltitude";
    case FrameType::Airspeed:
        return "Airspeed";
    case FrameType::Heartbeat:
        return "Heartbeat";
    case FrameType::Rpm:
        return "Rpm";
    case FrameType::Temperature:
        return "Temperature";
    case FrameType::Voltages:
        return "Voltages";
    case FrameType::VtxTelemetry:
        return "VtxTelemetry";
    case FrameType::Barometer:
        return "Barometer";
    case FrameType::Magnetometer:
        return "Magnetometer";
    case FrameType::AccelGyro:
        return "AccelGyro";
    case FrameType::LinkStatistics:
        return "LinkStatistics";
    case FrameType::LinkStatisticsRepeater:
        return "LinkStatisticsRepeater";
    case FrameType::RcChannels:
        return "RcChannels";
    case FrameType::LinkStatisticsRx:
        return "LinkStatisticsRx";
    case FrameType::LinkStatisticsTx:
        return "LinkStatisticsTx";
    case FrameType::Attitude:
        return "Attitude";
    case FrameType::MavlinkFc:
        return "MavlinkFc";
    case FrameType::FlightMode:
        return "FlightMode";
    case FrameType::EspNow:
        return "EspNow";
    case FrameType::GpsHome:
        return "GpsHome";
    case FrameType::ParameterPing:
        return "ParameterPing";
    case FrameType::DeviceInfo:
        return "DeviceInfo";
    case FrameType::ParameterEntry:
        return "ParameterEntry";
    case FrameType::ParameterRead:
        return "ParameterRead";
    case FrameType::ParameterWrite:
        return "ParameterWrite";
    case FrameType::Command:
        return "Command";
    case FrameType::Logging:
        return "Logging";
    case FrameType::Remote:
        return "Remote";
    case FrameType::Game:
        return "Game";
    case FrameType::MspRequest:
        return "MspRequest";
    case FrameType::MspResponse:
        return "MspResponse";
    case FrameType::ArduPilot:
        return "ArduPilot";
    case FrameType::MlrsToModule:
        return "MlrsToModule";
    case FrameType::MlrsToRemote:
        return "MlrsToRemote";
    case FrameType::Rotorflight:
        return "Rotorflight";
    case FrameType::MavlinkEnvelope:
        return "MavlinkEnvelope";
    case FrameType::MavlinkSysStatus:
        return "MavlinkSysStatus";
    }
    return "unknown";
}

FrameType
frame_type(const Message &message)
{
    return std::visit(
        []<class T>(const T &m)
        {
            if constexpr (std::same_as<T, message::Raw>)
            {
                return m.type;
            }
            else
            {
                return T::frame_type;
            }
        },
        message);
}

Result<Frame>
serialise(const Message &message)
{
    Frame frame{Address::FlightController, frame_type(message), {}, {}};
    // mLRS frames start with the address of the receiving device instead of 0xC8.
    if (frame.type == FrameType::MlrsToModule)
    {
        frame.sync = Address::Transmitter;
    }
    else if (frame.type == FrameType::MlrsToRemote)
    {
        frame.sync = Address::RemoteControl;
    }

    Result<std::vector<std::uint8_t>> payload = std::visit(
        [&frame]<class T>(const T &m) -> Result<std::vector<std::uint8_t>>
        {
            if constexpr (requires { m.route; })
            {
                frame.route = m.route;
            }
            if constexpr (std::same_as<T, message::Raw>)
            {
                frame.sync = m.sync;
                return m.payload;
            }
            else if constexpr (std::same_as<T, message::Command>)
            {
                return encode_command(m);
            }
            else
            {
                Writer ar;
                codec(ar, m);
                if (!ar.ok())
                {
                    return std::unexpected(Errc::invalid_value);
                }
                return ar.take();
            }
        },
        message);
    if (!payload)
    {
        return std::unexpected(payload.error());
    }
    if (frame.route && !is_extended(frame.type))
    {
        return std::unexpected(Errc::invalid_value);
    }
    frame.payload = std::move(*payload);
    return frame;
}

Result<Message>
deserialise(const Frame &frame)
{
    if (frame.route.has_value() != is_extended(frame.type))
    {
        return std::unexpected(Errc::malformed_payload);
    }
    if (frame.type == FrameType::Command)
    {
        return decode_command(frame);
    }
    return decode_known(frame);
}

namespace message
{

template <FrameType Type>
std::optional<unsigned>
BasicLinkStatistics<Type>::up_rf_power_mw() const
{
    constexpr std::array<unsigned, 9> table{0, 10, 25, 100, 500, 1000, 2000, 250, 50};
    if (up_rf_power >= table.size())
    {
        return std::nullopt;
    }
    return table[up_rf_power];
}

template <FrameType Type>
std::optional<ExpressLrsPacketRate>
BasicLinkStatistics<Type>::expresslrs_packet_rate() const
{
    static constexpr std::array<ExpressLrsPacketRate, 12> sub_ghz{{
        {"900 MHz", "25Hz"},
        {"900 MHz", "50Hz"},
        {"900 MHz", "100Hz"},
        {"900 MHz", "100Hz Full", true},
        {"900 MHz", "150Hz"},
        {"900 MHz", "200Hz"},
        {"900 MHz", "200Hz Full", true},
        {"900 MHz", "250Hz"},
        {"900 MHz", "333Hz Full", true},
        {"900 MHz", "500Hz"},
        {"900 MHz", "D50"},
        {"900 MHz", "K1000 Full", true},
    }};
    static constexpr std::array<ExpressLrsPacketRate, 17> two_ghz{{
        {"2.4 GHz", "25Hz"},
        {"2.4 GHz", "50Hz"},
        {"2.4 GHz", "100Hz"},
        {"2.4 GHz", "100Hz Full", true},
        {"2.4 GHz", "150Hz"},
        {"2.4 GHz", "200Hz"},
        {"2.4 GHz", "200Hz Full", true},
        {"2.4 GHz", "250Hz"},
        {"2.4 GHz", "333Hz Full", true},
        {"2.4 GHz", "500Hz"},
        {"2.4 GHz", "D250"},
        {"2.4 GHz", "D500"},
        {"2.4 GHz", "F500"},
        {"2.4 GHz", "F1000"},
        {"2.4 GHz", "DK250"},
        {"2.4 GHz", "DK500"},
        {"2.4 GHz", "K1000"},
    }};
    static constexpr std::array<ExpressLrsPacketRate, 2> dual_band{{
        {"dual band", "X100 Full", true},
        {"dual band", "X150"},
    }};

    const auto find = [this](std::span<const ExpressLrsPacketRate> rates, std::size_t first)
    {
        return rf_profile >= first && rf_profile < first + rates.size()
                   ? std::optional(rates[rf_profile - first])
                   : std::nullopt;
    };
    if (const std::optional<ExpressLrsPacketRate> rate = find(sub_ghz, 0))
    {
        return rate;
    }
    if (const std::optional<ExpressLrsPacketRate> rate = find(two_ghz, 20))
    {
        return rate;
    }
    return find(dual_band, 100);
}

template struct BasicLinkStatistics<FrameType::LinkStatistics>;
template struct BasicLinkStatistics<FrameType::LinkStatisticsRepeater>;

} // namespace message

} // namespace crsf
