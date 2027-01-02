#pragma once

#include "crsf/crsf.hpp"

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

/// Compares messages by their fields. The function fields() lists those of each type.
namespace comparison
{

using namespace crsf;

inline auto
fields(const Route &m)
{
    return std::tie(m.destination, m.origin);
}

inline auto
fields(const command::Raw &m)
{
    return std::tie(m.command_id, m.data);
}

inline auto
fields(const command::ScaleChannel &m)
{
    return std::tie(m.data);
}

inline auto
fields(const command::BluetoothEnable &m)
{
    return std::tie(m.enable);
}

inline auto
fields(const command::BluetoothEcho &m)
{
    return std::tie(m.data);
}

inline auto
fields(const command::OsdButtons &m)
{
    return std::tie(m.buttons);
}

inline auto
fields(const command::VtxSetFrequency &m)
{
    return std::tie(m.frequency_mhz);
}

inline auto
fields(const command::VtxPitModeOnPowerUp &m)
{
    return std::tie(m.pit_mode, m.pitmode_control, m.pitmode_switch);
}

inline auto
fields(const command::VtxSetDynamicPower &m)
{
    return std::tie(m.power_dbm);
}

inline auto
fields(const command::VtxSetPower &m)
{
    return std::tie(m.power_dbm);
}

inline auto
fields(const command::Hsv &m)
{
    return std::tie(m.hue, m.saturation, m.value);
}

inline auto
fields(const command::LedColour &m)
{
    return std::tie(m.colour);
}

inline auto
fields(const command::LedPulse &m)
{
    return std::tie(m.duration_ms, m.start, m.stop);
}

inline auto
fields(const command::LedBlink &m)
{
    return std::tie(m.interval, m.start, m.stop);
}

inline auto
fields(const command::LedShift &m)
{
    return std::tie(m.interval, m.colour);
}

inline auto
fields(const command::SpeedProposal &m)
{
    return std::tie(m.port_id, m.baud_rate);
}

inline auto
fields(const command::SpeedResponse &m)
{
    return std::tie(m.port_id, m.accepted);
}

inline auto
fields(const command::SetBindId &m)
{
    return std::tie(m.data);
}

inline auto
fields(const command::SelectModel &m)
{
    return std::tie(m.model);
}

inline auto
fields(const command::ModelReply &m)
{
    return std::tie(m.model);
}

inline auto
fields(const command::Subscribe &m)
{
    return std::tie(m.frame_type, m.max_interval_ms);
}

inline auto
fields(const command::Unsubscribe &m)
{
    return std::tie(m.frame_type);
}

inline auto
fields(const command::PopupSelection &m)
{
    return std::tie(m.text, m.value, m.min, m.max, m.default_value, m.unit);
}

inline auto
fields(const command::ScreenPopup &m)
{
    return std::tie(m.header, m.message, m.max_timeout_s, m.close_button, m.selection,
                    m.possible_values);
}

inline auto
fields(const command::ScreenSelection &m)
{
    return std::tie(m.value, m.accepted);
}

inline auto
fields(const command::Ack &m)
{
    return std::tie(m.command_id, m.subcommand_id, m.action, m.information);
}

inline auto
fields(const message::Raw &m)
{
    return std::tie(m.sync, m.type, m.route, m.payload);
}

inline auto
fields(const message::Gps &m)
{
    return std::tie(m.latitude, m.longitude, m.groundspeed, m.heading, m.altitude, m.satellites);
}

inline auto
fields(const message::GpsTime &m)
{
    return std::tie(m.year, m.month, m.day, m.hour, m.minute, m.second, m.millisecond);
}

inline auto
fields(const message::GpsExtended &m)
{
    return std::tie(m.fix_type, m.north_speed, m.east_speed, m.vertical_speed, m.speed_accuracy,
                    m.track_accuracy, m.altitude_ellipsoid, m.horizontal_accuracy,
                    m.vertical_accuracy, m.reserved, m.hdop, m.vdop);
}

inline auto
fields(const message::Variometer &m)
{
    return std::tie(m.vertical_speed);
}

inline auto
fields(const message::Battery &m)
{
    return std::tie(m.voltage, m.current, m.capacity_used, m.remaining, m.id);
}

inline auto
fields(const message::BaroAltitude &m)
{
    return std::tie(m.altitude, m.vertical_speed);
}

inline auto
fields(const message::Airspeed &m)
{
    return std::tie(m.speed);
}

inline auto
fields(const message::Heartbeat &m)
{
    return std::tie(m.origin_address);
}

inline auto
fields(const message::Rpm &m)
{
    return std::tie(m.source_id, m.values);
}

inline auto
fields(const message::Temperature &m)
{
    return std::tie(m.source_id, m.values);
}

inline auto
fields(const message::Voltages &m)
{
    return std::tie(m.source_id, m.values);
}

inline auto
fields(const message::VtxTelemetry &m)
{
    return std::tie(m.origin, m.power_dbm, m.frequency_mhz, m.pit_mode, m.pitmode_control,
                    m.pitmode_switch);
}

inline auto
fields(const message::Barometer &m)
{
    return std::tie(m.pressure, m.temperature);
}

inline auto
fields(const message::Magnetometer &m)
{
    return std::tie(m.x, m.y, m.z);
}

inline auto
fields(const message::AccelGyro &m)
{
    return std::tie(m.sample_time, m.gyro_x, m.gyro_y, m.gyro_z, m.acc_x, m.acc_y, m.acc_z,
                    m.gyro_temperature);
}

template <FrameType Type>
auto
fields(const message::BasicLinkStatistics<Type> &m)
{
    return std::tie(m.up_rssi_ant1, m.up_rssi_ant2, m.up_link_quality, m.up_snr, m.active_antenna,
                    m.rf_profile, m.up_rf_power, m.down_rssi, m.down_link_quality, m.down_snr);
}

inline auto
fields(const message::RcChannels &m)
{
    return std::tie(m.channels);
}

inline auto
fields(const message::LinkStatisticsRx &m)
{
    return std::tie(m.rssi, m.rssi_percent, m.link_quality, m.snr, m.rf_power_dbm, m.rssi_ant2,
                    m.active_antenna);
}

inline auto
fields(const message::LinkStatisticsTx &m)
{
    return std::tie(m.rssi, m.rssi_percent, m.link_quality, m.snr, m.rf_power_dbm, m.fps,
                    m.rssi_ant2, m.active_antenna);
}

inline auto
fields(const message::Attitude &m)
{
    return std::tie(m.pitch, m.roll, m.yaw);
}

inline auto
fields(const message::MavlinkFc &m)
{
    return std::tie(m.airspeed, m.base_mode, m.custom_mode, m.autopilot_type, m.firmware_type);
}

inline auto
fields(const message::FlightMode &m)
{
    return std::tie(m.mode);
}

inline auto
fields(const message::EspNow &m)
{
    return std::tie(m.seat_position, m.current_lap, m.lap_time_1, m.lap_time_2, m.free_text);
}

inline auto
fields(const message::GpsHome &m)
{
    return std::tie(m.latitude, m.longitude, m.altitude);
}

inline auto
fields(const message::ParameterPing &m)
{
    return std::tie(m.route);
}

inline auto
fields(const message::DeviceInfo &m)
{
    return std::tie(m.route, m.name, m.serial_number, m.hardware_id, m.firmware_id,
                    m.parameters_total, m.parameter_version);
}

inline auto
fields(const message::ParameterEntry &m)
{
    return std::tie(m.route, m.number, m.chunks_remaining, m.data);
}

inline auto
fields(const message::ParameterRead &m)
{
    return std::tie(m.route, m.number, m.chunk);
}

inline auto
fields(const message::ParameterWrite &m)
{
    return std::tie(m.route, m.number, m.data);
}

inline auto
fields(const message::Command &m)
{
    return std::tie(m.route, m.command);
}

inline auto
fields(const message::Logging &m)
{
    return std::tie(m.log_type, m.timestamp, m.parameters);
}

inline auto
fields(const message::TimingCorrection &m)
{
    return std::tie(m.route, m.update_interval, m.offset);
}

inline auto
fields(const message::GamePoints &m)
{
    return std::tie(m.route, m.points);
}

inline auto
fields(const message::GameCommand &m)
{
    return std::tie(m.route, m.code);
}

template <FrameType Type>
auto
fields(const message::BasicMsp<Type> &m)
{
    return std::tie(m.route, m.sequence, m.start, m.version, m.error, m.data);
}

inline auto
fields(const message::ArduPilotPacket &m)
{
    return std::tie(m.app_id, m.data);
}

inline auto
fields(const message::ArduPilotSingle &m)
{
    return std::tie(m.packet);
}

inline auto
fields(const message::ArduPilotStatusText &m)
{
    return std::tie(m.severity, m.text);
}

inline auto
fields(const message::ArduPilotMulti &m)
{
    return std::tie(m.packets);
}

inline auto
fields(const message::MlrsToModule &m)
{
    return std::tie(m.command, m.data);
}

inline auto
fields(const message::MlrsToRemote &m)
{
    return std::tie(m.command, m.data);
}

inline auto
fields(const message::Rotorflight &m)
{
    return std::tie(m.route, m.data);
}

inline auto
fields(const message::MavlinkEnvelope &m)
{
    return std::tie(m.last_chunk, m.current_chunk, m.data);
}

inline auto
fields(const message::MavlinkSysStatus &m)
{
    return std::tie(m.present, m.enabled, m.health);
}

template <class T>
constexpr bool is_optional = false;
template <class T>
constexpr bool is_optional<std::optional<T>> = true;

template <class T>
constexpr bool is_variant = false;
template <class... T>
constexpr bool is_variant<std::variant<T...>> = true;

/// @param a  message, command or field to compare
/// @param b  value to compare with
/// @return whether all fields are equal, except for rounding errors
template <class T>
bool
equal(const T &a, const T &b)
{
    if constexpr (std::floating_point<T>)
    {
        return std::abs(a - b) < 1e-9;
    }
    else if constexpr (std::integral<T> || std::is_enum_v<T>)
    {
        return a == b;
    }
    else if constexpr (is_optional<T>)
    {
        return a.has_value() == b.has_value() && (!a || equal(*a, *b));
    }
    else if constexpr (is_variant<T>)
    {
        return a.index() == b.index() && std::visit([&b]<class M>(const M &message)
                                                    { return equal(message, std::get<M>(b)); }, a);
    }
    else if constexpr (std::ranges::range<T>)
    {
        return std::ranges::equal(a, b, [](const auto &x, const auto &y) { return equal(x, y); });
    }
    else if constexpr (std::is_empty_v<T>)
    {
        return true; // command without a payload
    }
    else
    {
        return [&]<std::size_t... I>(std::index_sequence<I...>)
        {
            return (equal(std::get<I>(fields(a)), std::get<I>(fields(b))) && ...);
        }(std::make_index_sequence<std::tuple_size_v<decltype(fields(a))>>());
    }
}

} // namespace comparison
