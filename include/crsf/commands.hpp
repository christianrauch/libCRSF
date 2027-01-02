#pragma once

#include "crsf/command_base.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace crsf { enum class FrameType : std::uint8_t; }

/// Bodies of direct commands (frame type 0x32).
///
/// Commands whose payload the specification does not define carry it as raw
/// `data`. Commands without members have no payload.
///
/// Commands are sorted by their code, which starts their comment. "0x01.0x02" is
/// command 0x01 with subcommand 0x02.
namespace crsf::command
{

// 0x01 Flight controller

/// 0x01.0x01
struct ForceDisarm : CommandBase<0x01, 0x01>
{
};

/// 0x01.0x02
struct ScaleChannel : CommandBase<0x01, 0x02>
{
    std::vector<std::uint8_t> data;
};

// 0x03 Bluetooth

/// 0x03.0x01
struct BluetoothReset : CommandBase<0x03, 0x01>
{
};

/// 0x03.0x02
struct BluetoothEnable : CommandBase<0x03, 0x02>
{
    bool enable = false;
};

/// 0x03.0x64
struct BluetoothEcho : CommandBase<0x03, 0x64>
{
    std::vector<std::uint8_t> data;
};

// 0x05 OSD

/// 0x05.0x01
struct OsdButtons : CommandBase<0x05, 0x01>
{
    static constexpr std::uint8_t enter = 0x80, up = 0x40, down = 0x20, left = 0x10, right = 0x08;
    std::uint8_t buttons = 0; ///< Combination of the constants above.
};

// 0x08 VTX

/// 0x08.0x02
struct VtxSetFrequency : CommandBase<0x08, 0x02>
{
    std::uint16_t frequency_mhz = 0;
};

/// 0x08.0x04
struct VtxPitModeOnPowerUp : CommandBase<0x08, 0x04>
{
    bool pit_mode = false;
    std::uint8_t pitmode_control = 0; ///< 0=Off, 1=On, 2=Arm, 3=Failsafe
    std::uint8_t pitmode_switch = 0;  ///< 0=Ch5, 1=Ch5 inverted, ... 15=Ch12 inverted
};

/// 0x08.0x05
struct VtxPowerUpFromPitMode : CommandBase<0x08, 0x05>
{
};

/// 0x08.0x06: Must be repeated every second. After 3 s without it, the VTX returns
/// to the power of VtxSetPower.
struct VtxSetDynamicPower : CommandBase<0x08, 0x06>
{
    std::uint8_t power_dbm = 0;
};

/// 0x08.0x08
struct VtxSetPower : CommandBase<0x08, 0x08>
{
    std::uint8_t power_dbm = 0;
};

// 0x09 LED

/// Colour of an LED.
struct Hsv
{
    std::uint16_t hue = 0;       ///< 0-359 degrees
    std::uint8_t saturation = 0; ///< 0-100 percent
    std::uint8_t value = 0;      ///< 0-100 percent
};

/// 0x09.0x01
struct LedDefault : CommandBase<0x09, 0x01>
{
};

/// 0x09.0x02
struct LedColour : CommandBase<0x09, 0x02>
{
    Hsv colour;
};

/// 0x09.0x03
struct LedPulse : CommandBase<0x09, 0x03>
{
    std::uint16_t duration_ms = 0; ///< From start to stop
    Hsv start, stop;
};

/// 0x09.0x04
struct LedBlink : CommandBase<0x09, 0x04>
{
    std::uint16_t interval = 0; ///< The specification does not state the unit.
    Hsv start, stop;
};

/// 0x09.0x05
struct LedShift : CommandBase<0x09, 0x05>
{
    std::uint16_t interval = 0; ///< The specification does not state the unit.
    Hsv colour;
};

// 0x0A General

/// 0x0A.0x70
struct SpeedProposal : CommandBase<0x0A, 0x70>
{
    std::uint8_t port_id = 0;
    std::uint32_t baud_rate = 0;
};

/// 0x0A.0x71
struct SpeedResponse : CommandBase<0x0A, 0x71>
{
    std::uint8_t port_id = 0;
    bool accepted = false;
};

// 0x10 Crossfire

/// 0x10.0x01
struct ReceiverBind : CommandBase<0x10, 0x01>
{
};

/// 0x10.0x02
struct CancelBind : CommandBase<0x10, 0x02>
{
};

/// 0x10.0x03
struct SetBindId : CommandBase<0x10, 0x03>
{
    std::vector<std::uint8_t> data;
};

/// 0x10.0x05
struct SelectModel : CommandBase<0x10, 0x05>
{
    std::uint8_t model = 0;
};

/// 0x10.0x06
struct QueryModel : CommandBase<0x10, 0x06>
{
};

/// 0x10.0x07
struct ModelReply : CommandBase<0x10, 0x07>
{
    std::uint8_t model = 0;
};

/// 0x10.0x0A
struct EnableRxTelemetry : CommandBase<0x10, 0x0A>
{
};

/// 0x10.0x0B
struct DisableRxTelemetry : CommandBase<0x10, 0x0B>
{
};

/// 0x10.0x0C
struct FactoryReset : CommandBase<0x10, 0x0C>
{
};

/// 0x10.0x0D
struct FactoryFirmware : CommandBase<0x10, 0x0D>
{
};

// 0x13 RC over WiFi

/// 0x13.0x01
struct EnableWifiRc : CommandBase<0x13, 0x01>
{
};

/// 0x13.0x02
struct DisableWifiRc : CommandBase<0x13, 0x02>
{
};

// 0x20 Flow control

/// 0x20.0x01
struct Subscribe : CommandBase<0x20, 0x01>
{
    FrameType frame_type{};
    std::uint16_t max_interval_ms = 0;
};

/// 0x20.0x02
struct Unsubscribe : CommandBase<0x20, 0x02>
{
    FrameType frame_type{};
};

// 0x22 Screen

/// Value that can be changed in a ScreenPopup.
struct PopupSelection
{
    std::string text; ///< Must not be empty.
    std::uint8_t value = 0, min = 0, max = 0, default_value = 0;
    std::string unit;
};

/// 0x22.0x01
struct ScreenPopup : CommandBase<0x22, 0x01>
{
    std::string header;
    std::string message;
    std::uint8_t max_timeout_s = 0;
    bool close_button = false;
    std::optional<PopupSelection> selection;
    std::string possible_values; ///< Semicolon-separated; empty if absent.
};

/// 0x22.0x02
struct ScreenSelection : CommandBase<0x22, 0x02>
{
    std::uint8_t value = 0;
    bool accepted = false; ///< true = process, false = cancel
};

/// 0xFF: Acknowledges another command. Has no subcommand of its own.
struct Ack
{
    std::uint8_t command_id = 0;
    std::uint8_t subcommand_id = 0;
    std::uint8_t action = 0; ///< 1 = executed, 0 = incorrect or unsupported.
    std::string information;
};

/// Any command not listed above.
struct Raw
{
    std::uint8_t command_id = 0;
    std::vector<std::uint8_t> data; ///< Including the subcommand ID, excluding the command CRC.
};

/// Any command. Commands without a dedicated type are Raw.
using Command =
    std::variant<Raw, ForceDisarm, ScaleChannel, BluetoothReset, BluetoothEnable, BluetoothEcho,
                 OsdButtons, VtxSetFrequency, VtxPitModeOnPowerUp, VtxPowerUpFromPitMode,
                 VtxSetDynamicPower, VtxSetPower, LedDefault, LedColour, LedPulse, LedBlink,
                 LedShift, SpeedProposal, SpeedResponse, ReceiverBind, CancelBind, SetBindId,
                 SelectModel, QueryModel, ModelReply, EnableRxTelemetry, DisableRxTelemetry,
                 FactoryReset, FactoryFirmware, EnableWifiRc, DisableWifiRc, Subscribe, Unsubscribe,
                 ScreenPopup, ScreenSelection, Ack>;

} // namespace crsf::command
