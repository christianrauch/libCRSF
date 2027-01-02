#pragma once

#include "crsf/visibility.hpp"

#include <cstdint>
#include <string_view>

namespace crsf
{

/// Device addresses. 0x20-0x7F is a dynamic range used for NAT.
enum class Address : std::uint8_t
{
    Broadcast = 0x00,
    Cloud = 0x0E,
    UsbDevice = 0x10,
    BluetoothWifi = 0x12,
    WifiReceiver = 0x13,
    VideoReceiver = 0x14,
    Osd = 0x80,
    Esc1 = 0x90,
    Esc2 = 0x91,
    Esc3 = 0x92,
    Esc4 = 0x93,
    Esc5 = 0x94,
    Esc6 = 0x95,
    Esc7 = 0x96,
    Esc8 = 0x97,
    CurrentSensor = 0xC0,
    Gps = 0xC2,
    Blackbox = 0xC4,
    FlightController = 0xC8, ///< Also the serial sync byte.
    RaceTag = 0xCC,
    Vtx = 0xCE,
    RemoteControl = 0xEA,
    RepeaterReceiver = 0xEB,
    Receiver = 0xEC,
    RepeaterTransmitter = 0xED,
    Transmitter = 0xEE,
};

/// Destination and origin of a message from one device to another.
struct Route
{
    Address destination = Address::Broadcast;
    Address origin = Address::FlightController;
};

/// @param address  device address
/// @return the human-readable name, or "unknown" if it has none
CRSF_PUBLIC
std::string_view
to_string(Address address);

} // namespace crsf
