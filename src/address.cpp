#include "address.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace crsf
{
namespace
{

constexpr std::array<std::pair<Address, std::string_view>, 26> names{{
    {Address::Broadcast, "Broadcast"},
    {Address::Cloud, "Cloud"},
    {Address::UsbDevice, "UsbDevice"},
    {Address::BluetoothWifi, "BluetoothWifi"},
    {Address::WifiReceiver, "WifiReceiver"},
    {Address::VideoReceiver, "VideoReceiver"},
    {Address::Osd, "Osd"},
    {Address::Esc1, "Esc1"},
    {Address::Esc2, "Esc2"},
    {Address::Esc3, "Esc3"},
    {Address::Esc4, "Esc4"},
    {Address::Esc5, "Esc5"},
    {Address::Esc6, "Esc6"},
    {Address::Esc7, "Esc7"},
    {Address::Esc8, "Esc8"},
    {Address::CurrentSensor, "CurrentSensor"},
    {Address::Gps, "Gps"},
    {Address::Blackbox, "Blackbox"},
    {Address::FlightController, "FlightController"},
    {Address::RaceTag, "RaceTag"},
    {Address::Vtx, "Vtx"},
    {Address::RemoteControl, "RemoteControl"},
    {Address::RepeaterReceiver, "RepeaterReceiver"},
    {Address::Receiver, "Receiver"},
    {Address::RepeaterTransmitter, "RepeaterTransmitter"},
    {Address::Transmitter, "Transmitter"},
}};

} // namespace

bool
is_known(Address address)
{
    return std::ranges::contains(names, address, &std::pair<Address, std::string_view>::first);
}

std::string_view
to_string(Address address)
{
    for (const auto &[known, name] : names)
    {
        if (known == address)
        {
            return name;
        }
    }
    return "unknown";
}

} // namespace crsf
