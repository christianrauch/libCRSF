#include "samples.hpp"

namespace samples
{
template <class T, class F>
T
make(F &&init)
{
    T value;
    init(value);
    return value;
}

std::vector<command::Command>
commands()
{
    using namespace crsf::command;
    constexpr Hsv red{359, 100, 99}, blue{240, 3, 200};
    return {
        Raw{0x42, {1, 2, 3}},
        Raw{0x42, {}},
        ForceDisarm{},
        make<ScaleChannel>([](ScaleChannel &c) { c.data = {9, 8}; }),
        BluetoothReset{},
        make<BluetoothEnable>([](BluetoothEnable &c) { c.enable = true; }),
        make<BluetoothEcho>([](BluetoothEcho &c) { c.data = {0, 0xC8, 0xFF}; }),
        make<OsdButtons>([](OsdButtons &c) { c.buttons = OsdButtons::enter | OsdButtons::right; }),
        make<VtxSetFrequency>([](VtxSetFrequency &c) { c.frequency_mhz = 5865; }),
        make<VtxPitModeOnPowerUp>(
            [](VtxPitModeOnPowerUp &c)
            {
                c.pit_mode = true;
                c.pitmode_control = 2;
                c.pitmode_switch = 13;
            }),
        VtxPowerUpFromPitMode{},
        make<VtxSetDynamicPower>([](VtxSetDynamicPower &c) { c.power_dbm = 14; }),
        make<VtxSetPower>([](VtxSetPower &c) { c.power_dbm = 27; }),
        LedDefault{},
        make<LedColour>([&](LedColour &c) { c.colour = red; }),
        make<LedPulse>(
            [&](LedPulse &c)
            {
                c.duration_ms = 1000;
                c.start = red;
                c.stop = blue;
            }),
        make<LedBlink>(
            [&](LedBlink &c)
            {
                c.interval = 300;
                c.start = blue;
                c.stop = red;
            }),
        make<LedShift>(
            [&](LedShift &c)
            {
                c.interval = 258;
                c.colour = blue;
            }),
        make<SpeedProposal>(
            [](SpeedProposal &c)
            {
                c.port_id = 1;
                c.baud_rate = 1'870'000;
            }),
        make<SpeedResponse>(
            [](SpeedResponse &c)
            {
                c.port_id = 1;
                c.accepted = true;
            }),
        ReceiverBind{},
        CancelBind{},
        make<SetBindId>([](SetBindId &c) { c.data = {1, 2, 3, 4, 5, 6}; }),
        make<SelectModel>([](SelectModel &c) { c.model = 7; }),
        QueryModel{},
        make<ModelReply>([](ModelReply &c) { c.model = 8; }),
        EnableRxTelemetry{},
        DisableRxTelemetry{},
        FactoryReset{},
        FactoryFirmware{},
        EnableWifiRc{},
        DisableWifiRc{},
        make<Subscribe>(
            [](Subscribe &c)
            {
                c.frame_type = FrameType::Attitude;
                c.max_interval_ms = 500;
            }),
        make<Unsubscribe>([](Unsubscribe &c) { c.frame_type = FrameType::Attitude; }),
        make<ScreenPopup>(
            [](ScreenPopup &c)
            {
                c.header = "Hdr";
                c.message = "Message";
                c.max_timeout_s = 10;
                c.close_button = true;
            }),
        make<ScreenPopup>(
            [](ScreenPopup &c)
            {
                c.header = "Hdr";
                c.possible_values = "Yes;No";
            }),
        make<ScreenPopup>(
            [](ScreenPopup &c)
            {
                c.header = "Hdr";
                c.message = "Message";
                c.selection = PopupSelection{"Power", 50, 1, 100, 25, "%"};
                c.possible_values = "Ok;Cancel";
            }),
        make<ScreenSelection>(
            [](ScreenSelection &c)
            {
                c.value = 3;
                c.accepted = true;
            }),
        Ack{0x10, 0x0C, 1, "resetting"},
    };
}

std::vector<Message>
messages()
{
    std::vector<Message> m{
        message::Raw{Address::FlightController, static_cast<FrameType>(0x27), {}, {1, 2}},
        message::Raw{Address::FlightController, static_cast<FrameType>(0x78), Route{}, {5}},
        message::Raw{Address::FlightController, FrameType::Remote, Route{}, {0x01, 7}},
        make<message::Gps>(
            [](message::Gps &g)
            {
                g.latitude = 12.3456789;
                g.longitude = -98.7654321;
                g.groundspeed = 12.3;
                g.heading = 359.99;
                g.altitude = 541;
                g.satellites = 17;
            }),
        make<message::GpsTime>(
            [](message::GpsTime &g)
            {
                g.year = 2026;
                g.month = 12;
                g.day = 28;
                g.hour = 23;
                g.minute = 58;
                g.second = 59;
                g.millisecond = 999;
            }),
        make<message::GpsExtended>(
            [](message::GpsExtended &g)
            {
                g.fix_type = 3;
                g.north_speed = -1;
                g.east_speed = 2;
                g.vertical_speed = -300;
                g.speed_accuracy = 4;
                g.track_accuracy = 0.5;
                g.altitude_ellipsoid = 600;
                g.horizontal_accuracy = 7;
                g.vertical_accuracy = 8;
                g.reserved = 9;
                g.hdop = 1;
                g.vdop = 1.1;
            }),
        make<message::Variometer>([](message::Variometer &v) { v.vertical_speed = -250; }),
        make<message::Battery>(
            [](message::Battery &b)
            {
                b.voltage = 16.8;
                b.current = -0.3;
                b.capacity_used = 0x123456;
                b.remaining = 77;
            }),
        make<message::Battery>(
            [](message::Battery &b)
            {
                b.voltage = 16.8;
                b.id = std::uint8_t{2};
            }),
        make<message::BaroAltitude>([](message::BaroAltitude &b) { b.altitude = 123.4; }),
        make<message::Airspeed>([](message::Airspeed &a) { a.speed = 100.1; }),
        make<message::Heartbeat>([](message::Heartbeat &h) { h.origin_address = 0xC8; }),
        make<message::Rpm>(
            [](message::Rpm &r)
            {
                r.source_id = 1;
                r.values = {8388607, -8388608, 0, -1};
            }),
        make<message::Temperature>(
            [](message::Temperature &t)
            {
                t.source_id = 0xEC;
                t.values = {25, -5.1};
            }),
        make<message::Voltages>(
            [](message::Voltages &v)
            {
                v.source_id = 128;
                v.values.assign(message::Voltages::max_values, 3850);
            }),
        make<message::VtxTelemetry>(
            [](message::VtxTelemetry &v)
            {
                v.power_dbm = 14;
                v.frequency_mhz = 5865;
                v.pit_mode = true;
                v.pitmode_control = 2;
                v.pitmode_switch = 9;
            }),
        make<message::Barometer>(
            [](message::Barometer &b)
            {
                b.pressure = 101325;
                b.temperature = -5.12;
            }),
        make<message::Magnetometer>(
            [](message::Magnetometer &v)
            {
                v.x = 1 / 3.0;
                v.y = -2 / 3.0;
                v.z = 100;
            }),
        make<message::AccelGyro>(
            [](message::AccelGyro &a)
            {
                a.sample_time = 0xFEDCBA98;
                a.gyro_x = 1 / (32767 / 2000.0);
                a.gyro_y = -2 / (32767 / 2000.0);
                a.gyro_z = 3 / (32767 / 2000.0);
                a.acc_x = -4 / (32767 / 16.0);
                a.acc_y = 5 / (32767 / 16.0);
                a.acc_z = 2048 / (32767 / 16.0);
                a.gyro_temperature = 42.1;
            }),
        make<message::RcChannels>(
            [](message::RcChannels &r)
            {
                for (std::size_t i = 0; i < 16; ++i)
                {
                    r.channels[i] = 987.5 + 67.5 * static_cast<double>(i);
                }
                r.channels[15] = message::RcChannels::expresslrs_no_value;
            }),
        make<message::LinkStatisticsRx>(
            [](message::LinkStatisticsRx &l)
            {
                l.rssi = -60;
                l.rssi_percent = 90;
                l.link_quality = 99;
                l.snr = -7;
                l.rf_power_dbm = 20;
            }),
        make<message::LinkStatisticsRx>(
            [](message::LinkStatisticsRx &l)
            {
                l.rssi_ant2 = std::int16_t{-61};
                l.active_antenna = std::uint8_t{1};
            }),
        make<message::LinkStatisticsTx>(
            [](message::LinkStatisticsTx &l)
            {
                l.rssi = -60;
                l.rssi_percent = 90;
                l.link_quality = 99;
                l.snr = -7;
                l.rf_power_dbm = 20;
                l.fps = 150;
            }),
        make<message::LinkStatisticsTx>(
            [](message::LinkStatisticsTx &l)
            {
                l.fps = 500;
                l.rssi_ant2 = std::int16_t{-61};
                l.active_antenna = std::uint8_t{1};
            }),
        make<message::Attitude>(
            [](message::Attitude &a)
            {
                a.pitch = -3.1415;
                a.roll = 0.0001;
                a.yaw = 3.1415;
            }),
        make<message::MavlinkFc>(
            [](message::MavlinkFc &f)
            {
                f.airspeed = -5;
                f.base_mode = 0x81;
                f.custom_mode = 0x01020304;
                f.autopilot_type = 3;
                f.firmware_type = 2;
            }),
        make<message::FlightMode>([](message::FlightMode &f) { f.mode = "ACRO*"; }),
        make<message::EspNow>(
            [](message::EspNow &e)
            {
                e.seat_position = 1;
                e.current_lap = 2;
                e.lap_time_1 = "00:59.999";
                e.lap_time_2 = "123456789012345"; // full length, not terminated
                e.free_text = "Hello";
            }),
        make<message::GpsHome>(
            [](message::GpsHome &g)
            {
                g.latitude = -1e-7;
                g.longitude = 2e-7;
                g.altitude = -997;
            }),
        message::ParameterPing{},
        make<message::DeviceInfo>(
            [](message::DeviceInfo &d)
            {
                d.name = "Test Device";
                d.serial_number = 0x454C5253;
                d.hardware_id = 1;
                d.firmware_id = 0x00030500;
                d.parameters_total = 8;
                d.parameter_version = 1;
            }),
        make<message::ParameterRead>(
            [](message::ParameterRead &p)
            {
                p.number = 5;
                p.chunk = 1;
            }),
        make<message::ParameterWrite>(
            [](message::ParameterWrite &p)
            {
                p.number = 5;
                p.data = {0, 0, 1, 2};
            }),
        make<message::Logging>(
            [](message::Logging &l)
            {
                l.log_type = 1;
                l.timestamp = 123456;
                l.parameters = {1, 0xFFFFFFFF};
            }),
        make<message::TimingCorrection>(
            [](message::TimingCorrection &t)
            {
                t.update_interval = 4000;
                t.offset = -123.4;
            }),
        make<message::GamePoints>([](message::GamePoints &g) { g.points = -10; }),
        make<message::GameCommand>([](message::GameCommand &g) { g.code = 0xABCD; }),
        make<message::ArduPilotSingle>([](message::ArduPilotSingle &a)
                                       { a.packet = {0x5006, 0xDEADBEEF}; }),
        make<message::ArduPilotStatusText>(
            [](message::ArduPilotStatusText &a)
            {
                a.severity = 4;
                a.text = "PreArm: check";
            }),
        make<message::ArduPilotMulti>([](message::ArduPilotMulti &a)
                                      { a.packets.assign(9, {0x5001, 0x01020304}); }),
        make<message::MlrsToModule>(
            [](message::MlrsToModule &a)
            {
                a.command = 3;
                a.data = {1, 2};
            }),
        make<message::MlrsToRemote>(
            [](message::MlrsToRemote &a)
            {
                a.command = 4;
                a.data = {3};
            }),
        make<message::Rotorflight>([](message::Rotorflight &r) { r.data = {1, 0, 2}; }),
        make<message::MavlinkSysStatus>(
            [](message::MavlinkSysStatus &s)
            {
                s.present = 7;
                s.enabled = 5;
                s.health = 1;
            }),
    };
    const auto link = []<class T>(T l)
    {
        l.up_rssi_ant1 = -50;
        l.up_rssi_ant2 = -51;
        l.up_link_quality = 100;
        l.up_snr = -12;
        l.active_antenna = 1;
        l.rf_profile = 2;
        l.up_rf_power = 7;
        l.down_rssi = -70;
        l.down_link_quality = 98;
        l.down_snr = 9;
        return l;
    };
    m.emplace_back(link(message::LinkStatistics{}));
    m.emplace_back(link(message::LinkStatisticsRepeater{}));

    for (const command::Command &command : commands())
    {
        m.emplace_back(make<message::Command>([&](message::Command &c) { c.command = command; }));
    }
    m.emplace_back(message::ParameterEntry{{}, 5, 2, std::vector<std::uint8_t>(56, 0xC8)});
    m.emplace_back(message::ParameterEntry{{}, 5, 0, {1, 2, 3}});

    const std::vector<std::uint8_t> chunk(57, 0xC8);
    m.emplace_back(message::MspRequest{{}, 15, true, 2, false, chunk});
    m.emplace_back(message::MspRequest{{}, 0, false, 2, false, {1, 2, 3}});
    m.emplace_back(message::MspResponse{{}, 1, true, 1, true, chunk});
    m.emplace_back(message::MspResponse{{}, 2, false, 1, false, {4}});
    m.emplace_back(message::MavlinkEnvelope{{}, 4, 0, std::vector<std::uint8_t>(58, 0xFD)});
    m.emplace_back(message::MavlinkEnvelope{{}, 4, 4, {0xFD, 5}});

    const Route route{Address::Transmitter, Address::RemoteControl};
    for (Message &message : m)
    {
        std::visit(
            [&route]<class T>(T &routed)
            {
                if constexpr (std::same_as<T, message::Raw>)
                {
                    routed.route = routed.route.transform([&route](Route) { return route; });
                }
                else if constexpr (requires { routed.route; })
                {
                    routed.route = route;
                }
            },
            message);
    }
    return m;
}

} // namespace samples
