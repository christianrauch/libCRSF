#pragma once

#include "crsf/address.hpp"
#include "crsf/commands.hpp"
#include "crsf/message_base.hpp"
#include "crsf/visibility.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/// Fields hold values in the units of the CRSF specification. When a message is
/// sent, floating-point values are rounded and limited to what the protocol can
/// represent. Integers, texts and lists that do not fit are an error.
///
/// Messages are sorted by the code of their frame type, which starts their comment.
/// "0x3A.0x10" is frame type 0x3A with sub type 0x10.
namespace crsf
{

/// Type of a frame, which determines the layout of its payload.
enum class FrameType : std::uint8_t
{
    Gps = 0x02,
    GpsTime = 0x03,
    GpsExtended = 0x06,
    Variometer = 0x07,
    Battery = 0x08,
    BaroAltitude = 0x09,
    Airspeed = 0x0A,
    Heartbeat = 0x0B,
    Rpm = 0x0C,
    Temperature = 0x0D,
    Voltages = 0x0E,
    VtxTelemetry = 0x10,
    Barometer = 0x11,
    Magnetometer = 0x12,
    AccelGyro = 0x13,
    LinkStatistics = 0x14,
    LinkStatisticsRepeater = 0x15,
    RcChannels = 0x16,
    LinkStatisticsRx = 0x1C,
    LinkStatisticsTx = 0x1D,
    Attitude = 0x1E,
    MavlinkFc = 0x1F,
    FlightMode = 0x21,
    EspNow = 0x22,
    GpsHome = 0x23,
    ParameterPing = 0x28,
    DeviceInfo = 0x29,
    ParameterEntry = 0x2B,
    ParameterRead = 0x2C,
    ParameterWrite = 0x2D,
    Command = 0x32,
    Logging = 0x34,
    Remote = 0x3A,
    Game = 0x3C,
    MspRequest = 0x7A,
    MspResponse = 0x7B,
    ArduPilot = 0x80,
    MlrsToModule = 0x81,
    MlrsToRemote = 0x82,
    Rotorflight = 0x88,
    MavlinkEnvelope = 0xAA,
    MavlinkSysStatus = 0xAC,
};

/// @param type  frame type
/// @return the human-readable name, or "unknown" if it has none
CRSF_PUBLIC
std::string_view
to_string(FrameType type);

namespace message
{

/// 0x02
struct Gps : BroadcastMessageBase<FrameType::Gps>
{
    double latitude = 0;    ///< degrees
    double longitude = 0;   ///< degrees
    double groundspeed = 0; ///< km/h
    double heading = 0;     ///< degrees
    double altitude = 0;    ///< m
    std::uint8_t satellites = 0;
};

/// 0x03
struct GpsTime : BroadcastMessageBase<FrameType::GpsTime>
{
    std::int16_t year = 0;
    std::uint8_t month = 0, day = 0, hour = 0, minute = 0, second = 0;
    std::uint16_t millisecond = 0;
};

/// 0x06
struct GpsExtended : BroadcastMessageBase<FrameType::GpsExtended>
{
    std::uint8_t fix_type = 0;
    std::int16_t north_speed = 0;         ///< cm/s, positive = north
    std::int16_t east_speed = 0;          ///< cm/s, positive = east
    std::int16_t vertical_speed = 0;      ///< cm/s, positive = up
    std::int16_t speed_accuracy = 0;      ///< cm/s, horizontal
    double track_accuracy = 0;            ///< degrees, of the heading
    std::int16_t altitude_ellipsoid = 0;  ///< m above the GPS ellipsoid
    std::int16_t horizontal_accuracy = 0; ///< cm
    std::int16_t vertical_accuracy = 0;   ///< cm
    std::uint8_t reserved = 0;
    double hdop = 0; ///< Horizontal dilution of precision
    double vdop = 0; ///< Vertical dilution of precision
};

/// 0x07
struct Variometer : BroadcastMessageBase<FrameType::Variometer>
{
    std::int16_t vertical_speed = 0; ///< cm/s
};

/// 0x08
struct Battery : BroadcastMessageBase<FrameType::Battery>
{
    double voltage = 0;              ///< V
    double current = 0;              ///< A
    std::uint32_t capacity_used = 0; ///< mAh, at most 16777215
    std::uint8_t remaining = 0;      ///< percent
    std::optional<std::uint8_t> id;  ///< Sensor ID; absent means 0.
};

/// 0x09
struct BaroAltitude : BroadcastMessageBase<FrameType::BaroAltitude>
{
    double altitude = 0;       ///< m above the starting point
    double vertical_speed = 0; ///< cm/s
};

/// 0x0A
struct Airspeed : BroadcastMessageBase<FrameType::Airspeed>
{
    double speed = 0; ///< km/h
};

/// 0x0B
struct Heartbeat : BroadcastMessageBase<FrameType::Heartbeat>
{
    std::int16_t origin_address = 0;
};

/// 0x0C
struct Rpm : BroadcastMessageBase<FrameType::Rpm>
{
    static constexpr std::size_t max_values = 19;
    std::uint8_t source_id = 0;
    std::vector<std::int32_t> values; ///< 1-19 values in revolutions per minute; negative = reverse
};

/// 0x0D
struct Temperature : BroadcastMessageBase<FrameType::Temperature>
{
    static constexpr std::size_t max_values = 20;
    std::uint8_t source_id = 0;
    std::vector<double> values; ///< At most 20 values in degrees Celsius
};

/// 0x0E
struct Voltages : BroadcastMessageBase<FrameType::Voltages>
{
    static constexpr std::size_t max_values = 29;
    std::uint8_t source_id = 0;        ///< 0-127: cells of one battery, 128-255: other
    std::vector<std::uint16_t> values; ///< At most 29 values in mV
};

/// 0x10
struct VtxTelemetry : BroadcastMessageBase<FrameType::VtxTelemetry>
{
    Address origin = Address::Vtx;
    std::uint8_t power_dbm = 0;
    std::uint16_t frequency_mhz = 0;
    bool pit_mode = false;
    std::uint8_t pitmode_control = 0; ///< 0=Off, 1=On, 2=Switch, 3=Failsafe
    std::uint8_t pitmode_switch = 0;  ///< 0=Ch5, 1=Ch5 inverted, ... 15=Ch12 inverted
};

/// 0x11
struct Barometer : BroadcastMessageBase<FrameType::Barometer>
{
    std::int32_t pressure = 0; ///< Pa
    double temperature = 0;    ///< degrees Celsius
};

/// 0x12
struct Magnetometer : BroadcastMessageBase<FrameType::Magnetometer>
{
    double x = 0, y = 0, z = 0; ///< milligauss
};

/// 0x13
struct AccelGyro : BroadcastMessageBase<FrameType::AccelGyro>
{
    std::uint32_t sample_time = 0;             ///< Timestamp in us
    double gyro_x = 0, gyro_y = 0, gyro_z = 0; ///< degrees/s, up to +-2000
    double acc_x = 0, acc_y = 0, acc_z = 0;    ///< g, up to +-16
    double gyro_temperature = 0;               ///< degrees Celsius
};

/// Packet rate of the radio link of ExpressLRS.
struct ExpressLrsPacketRate
{
    std::string_view band; ///< "900 MHz", "2.4 GHz" or "dual band"
    std::string_view name; ///< As in the ExpressLRS menu, e.g. "250Hz" or "100Hz Full"

    /// With full resolution, the meaning of the channels depends on the switch
    /// mode. Otherwise, channel 5 has only two positions (armed or not), 13 is
    /// not transmitted, 14 is a copy of 5, 15 is the link quality and 16 the RSSI.
    bool full_resolution = false;
};

/// Common content of LinkStatistics and LinkStatisticsRepeater, which are used
/// instead of this template.
///
/// @tparam Type  type of the frame that carries the message
template <FrameType Type>
struct BasicLinkStatistics : BroadcastMessageBase<Type>
{
    std::int16_t up_rssi_ant1 = 0;    ///< dBm, from -255 to 0
    std::int16_t up_rssi_ant2 = 0;    ///< dBm, from -255 to 0
    std::uint8_t up_link_quality = 0; ///< percent
    std::int8_t up_snr = 0;           ///< dB
    std::uint8_t active_antenna = 0;
    std::uint8_t rf_profile = 0;  ///< 0=4fps, 1=50fps, 2=150fps; see also expresslrs_packet_rate()
    std::uint8_t up_rf_power = 0; ///< Index, see up_rf_power_mw()
    std::int16_t down_rssi = 0;   ///< dBm, from -255 to 0
    std::uint8_t down_link_quality = 0; ///< percent
    std::int8_t down_snr = 0;           ///< dB

    /// @return the transmit power in mW, or nullopt for an index unknown to the
    ///         specification
    CRSF_PUBLIC
    std::optional<unsigned>
    up_rf_power_mw() const;

    /// Meaning that ExpressLRS 4.x gives to `rf_profile`. ExpressLRS 3.x used
    /// different numbers.
    ///
    /// @return the packet rate, or nullopt if the number is not known
    CRSF_PUBLIC
    std::optional<ExpressLrsPacketRate>
    expresslrs_packet_rate() const;
};

/// 0x14
using LinkStatistics = BasicLinkStatistics<FrameType::LinkStatistics>;

/// 0x15: Link between repeater (ground side) and vehicle.
using LinkStatisticsRepeater = BasicLinkStatistics<FrameType::LinkStatisticsRepeater>;

/// 0x16
struct RcChannels : BroadcastMessageBase<FrameType::RcChannels>
{
    /// Value with which ExpressLRS marks a channel that is not transmitted in the
    /// current switch mode. It is above all values that ExpressLRS transmits.
    static constexpr double expresslrs_no_value = 2159.375;

    /// Pulse widths in us, from 880 to 2159.375. The centre is 1500.
    std::array<double, 16> channels{
        1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500,
        1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500,
    };
};

/// 0x1C
struct LinkStatisticsRx : BroadcastMessageBase<FrameType::LinkStatisticsRx>
{
    std::int16_t rssi = 0;         ///< Antenna 1 in dBm, from -255 to 0
    std::uint8_t rssi_percent = 0; ///< percent
    std::uint8_t link_quality = 0; ///< percent
    std::int8_t snr = 0;           ///< dB
    std::uint8_t rf_power_dbm = 0;
    std::optional<std::int16_t> rssi_ant2;      ///< dBm, from -255 to 0; 0 if disabled
    std::optional<std::uint8_t> active_antenna; ///< Requires rssi_ant2.
};

/// 0x1D
struct LinkStatisticsTx : BroadcastMessageBase<FrameType::LinkStatisticsTx>
{
    std::int16_t rssi = 0;         ///< Antenna 1 in dBm, from -255 to 0
    std::uint8_t rssi_percent = 0; ///< percent
    std::uint8_t link_quality = 0; ///< percent
    std::int8_t snr = 0;           ///< dB
    std::uint8_t rf_power_dbm = 0;
    double fps = 0;                             ///< RF frames per second
    std::optional<std::int16_t> rssi_ant2;      ///< dBm, from -255 to 0; 0 if disabled
    std::optional<std::uint8_t> active_antenna; ///< Requires rssi_ant2.
};

/// 0x1E
struct Attitude : BroadcastMessageBase<FrameType::Attitude>
{
    double pitch = 0, roll = 0, yaw = 0; ///< radians; wrapped to +-pi when sent
};

/// 0x1F
struct MavlinkFc : BroadcastMessageBase<FrameType::MavlinkFc>
{
    std::int16_t airspeed = 0;  ///< The specification does not state the unit.
    std::uint8_t base_mode = 0; ///< MAV_MODE_FLAG
    std::uint32_t custom_mode = 0;
    std::uint8_t autopilot_type = 0; ///< MAV_AUTOPILOT
    std::uint8_t firmware_type = 0;  ///< MAV_TYPE
};

/// 0x21
struct FlightMode : BroadcastMessageBase<FrameType::FlightMode>
{
    std::string mode;
};

/// 0x22
struct EspNow : BroadcastMessageBase<FrameType::EspNow>
{
    std::uint8_t seat_position = 0;
    std::uint8_t current_lap = 0;
    std::string lap_time_1; ///< At most 15 characters
    std::string lap_time_2; ///< At most 15 characters
    std::string free_text;  ///< At most 20 characters
};

/// 0x23
struct GpsHome : BroadcastMessageBase<FrameType::GpsHome>
{
    double latitude = 0;  ///< degrees
    double longitude = 0; ///< degrees
    double altitude = 0;  ///< m
};

/// 0x28
struct ParameterPing : RoutedMessageBase<FrameType::ParameterPing>
{
};

/// 0x29
struct DeviceInfo : RoutedMessageBase<FrameType::DeviceInfo>
{
    std::string name;
    std::uint32_t serial_number = 0;
    std::uint32_t hardware_id = 0;
    std::uint32_t firmware_id = 0;
    std::uint8_t parameters_total = 0;
    std::uint8_t parameter_version = 0;
};

/// 0x2B: One chunk of a parameter entry. ParameterClient joins and decodes them.
struct ParameterEntry : RoutedMessageBase<FrameType::ParameterEntry>
{
    std::uint8_t number = 0;
    std::uint8_t chunks_remaining = 0;
    std::vector<std::uint8_t> data;
};

/// 0x2C
struct ParameterRead : RoutedMessageBase<FrameType::ParameterRead>
{
    std::uint8_t number = 0;
    std::uint8_t chunk = 0;
};

/// 0x2D: Request and confirmation of a value change. The encoding of `data` depends
/// on the parameter's type; ParameterClient::write() takes care of it.
struct ParameterWrite : RoutedMessageBase<FrameType::ParameterWrite>
{
    std::uint8_t number = 0;
    std::vector<std::uint8_t> data;
};

/// 0x32: Direct command. Its inner CRC is generated and verified automatically.
struct Command : RoutedMessageBase<FrameType::Command>
{
    command::Command command;
};

/// 0x34
struct Logging : BroadcastMessageBase<FrameType::Logging>
{
    std::uint16_t log_type = 0;
    std::uint32_t timestamp = 0; ///< The specification does not state the unit.
    std::vector<std::uint32_t> parameters;
};

/// 0x3A.0x10: "CRSF Shot" or "RC sync".
struct TimingCorrection : RoutedMessageBase<FrameType::Remote>
{
    double update_interval = 0; ///< us between RC frames
    double offset = 0;          ///< us, positive = data came too early
};

/// 0x3C.0x01
struct GamePoints : RoutedMessageBase<FrameType::Game>
{
    std::int16_t points = 0;
};

/// 0x3C.0x02
struct GameCommand : RoutedMessageBase<FrameType::Game>
{
    std::uint16_t code = 0;
};

/// One chunk of a message of the MultiWii Serial Protocol (MSP), with which
/// Betaflight and similar flight controllers are configured. Splitting and
/// joining longer messages is left to the user.
///
/// Common content of MspRequest and MspResponse, which are used instead of this
/// template.
///
/// @tparam Type  type of the frame that carries the message
template <FrameType Type>
struct BasicMsp : RoutedMessageBase<Type>
{
    static constexpr std::size_t max_chunk = 57;
    std::uint8_t sequence = 0; ///< 0-15, cyclic
    bool start = false;        ///< First or only chunk of an MSP message
    std::uint8_t version = 1;  ///< MSP version 1 or 2
    bool error = false;        ///< Responses only
    std::vector<std::uint8_t> data;
};

/// 0x7A
using MspRequest = BasicMsp<FrameType::MspRequest>;

/// 0x7B
using MspResponse = BasicMsp<FrameType::MspResponse>;

/// One value of the ArduPilot telemetry. The ID determines the meaning of the data.
struct ArduPilotPacket
{
    std::uint16_t app_id = 0;
    std::uint32_t data = 0;
};

/// 0x80.0xF0
struct ArduPilotSingle : BroadcastMessageBase<FrameType::ArduPilot>
{
    ArduPilotPacket packet;
};

/// 0x80.0xF1
struct ArduPilotStatusText : BroadcastMessageBase<FrameType::ArduPilot>
{
    std::uint8_t severity = 0;
    std::string text; ///< At most 49 characters
};

/// 0x80.0xF2
struct ArduPilotMulti : BroadcastMessageBase<FrameType::ArduPilot>
{
    std::vector<ArduPilotPacket> packets; ///< At most 9
};

/// 0x81: mLRS mBridge message from remote control to module.
struct MlrsToModule : BroadcastMessageBase<FrameType::MlrsToModule>
{
    std::uint8_t command = 0;
    std::vector<std::uint8_t> data;
};

/// 0x82: mLRS mBridge message from module to remote control.
struct MlrsToRemote : BroadcastMessageBase<FrameType::MlrsToRemote>
{
    std::uint8_t command = 0;
    std::vector<std::uint8_t> data;
};

/// 0x88: Telemetry whose format depends on the Rotorflight version.
struct Rotorflight : RoutedMessageBase<FrameType::Rotorflight>
{
    std::vector<std::uint8_t> data;
};

/// 0xAA: One chunk of a MAVLink frame. Joining the chunks is left to the user.
struct MavlinkEnvelope : BroadcastMessageBase<FrameType::MavlinkEnvelope>
{
    static constexpr std::size_t max_chunk = 58;
    std::uint8_t last_chunk = 0;    ///< 0-15, index of the last chunk ("total_chunks")
    std::uint8_t current_chunk = 0; ///< 0-15, index of this chunk
    std::vector<std::uint8_t> data;
};

/// 0xAC: MAV_SYS_STATUS_SENSOR bit masks.
struct MavlinkSysStatus : BroadcastMessageBase<FrameType::MavlinkSysStatus>
{
    std::uint32_t present = 0, enabled = 0, health = 0;
};

/// Any frame without a dedicated message type, e.g. reserved ones. Received frames
/// contain a route if their type has addresses. When sent without one, the payload
/// directly follows the type.
struct Raw
{
    Address sync; ///< First byte of the frame
    FrameType type{};
    std::optional<Route> route; ///< Not allowed for frame types without addresses.
    std::vector<std::uint8_t> payload;
};

} // namespace message

/// Any message. Frames without a dedicated type are message::Raw.
using Message =
    std::variant<message::Raw, message::Gps, message::GpsTime, message::GpsExtended,
                 message::Variometer, message::Battery, message::BaroAltitude, message::Airspeed,
                 message::Heartbeat, message::Rpm, message::Temperature, message::Voltages,
                 message::VtxTelemetry, message::Barometer, message::Magnetometer,
                 message::AccelGyro, message::LinkStatistics, message::LinkStatisticsRepeater,
                 message::RcChannels, message::LinkStatisticsRx, message::LinkStatisticsTx,
                 message::Attitude, message::MavlinkFc, message::FlightMode, message::EspNow,
                 message::GpsHome, message::ParameterPing, message::DeviceInfo,
                 message::ParameterEntry, message::ParameterRead, message::ParameterWrite,
                 message::Command, message::Logging, message::TimingCorrection, message::GamePoints,
                 message::GameCommand, message::MspRequest, message::MspResponse,
                 message::ArduPilotSingle, message::ArduPilotStatusText, message::ArduPilotMulti,
                 message::MlrsToModule, message::MlrsToRemote, message::Rotorflight,
                 message::MavlinkEnvelope, message::MavlinkSysStatus>;

/// @param message  any message
/// @return the type of the frame that carries the message
CRSF_PUBLIC
FrameType
frame_type(const Message &message);

} // namespace crsf
