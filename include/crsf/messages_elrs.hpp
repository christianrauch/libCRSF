#pragma once

#include "crsf/address.hpp"
#include "crsf/messages.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/// Messages of ExpressLRS that are not part of the CRSF specification. Requests can be passed to
/// Connection::send(). Responses are created from the received message of their base class.
namespace crsf::message::elrs
{

/// 0x32, "bl": Restart a receiver into the bootloader, which ends the radio link until it is
/// power cycled. Receivers do not acknowledge the command.
struct Bootloader : Raw
{
    Bootloader() : Raw{Address::Receiver, FrameType::Command, {}, {'b', 'l'}} {}
};

/// 0x32, "bd": Let a receiver enter binding mode, which ends the radio link. Receivers do not
/// acknowledge the command. They also support command::ReceiverBind of the specification.
struct Bind : Raw
{
    Bind() : Raw{Address::Receiver, FrameType::Command, {}, {'b', 'd'}} {}
};

/// 0x32, "mm": Store the model ID in a receiver, which does not acknowledge the command. If the ID
/// does not match the transmitter, the receiver stops sending channels.
struct SetModelId : Raw
{
    /// @param model_id  0 to 63, 255 = off
    explicit SetModelId(std::uint8_t model_id)
        : Raw{Address::Receiver, FrameType::Command, {}, {'m', 'm', model_id}}
    {
    }
};

/// 0x2D: Asks the transmitter for its status. ExpressLRS uses a change of parameter 0 for
/// this, which is no real parameter. Nothing is changed.
struct StatusRequest : ParameterWrite
{
    /// Number that is handled as a request for the status
    static constexpr std::uint8_t status_number = 0;

    StatusRequest()
    {
        route = {Address::Transmitter, Address::FlightController};
        number = status_number;
        data = {0}; // value, not evaluated by the transmitter
    }
};

/// 0x2E: Answer to StatusRequest. Memory layout of the payload:
///
/// | Byte | Type   | Content                                                     |
/// |------|--------|-------------------------------------------------------------|
/// | 0    | uint8  | bad packets from the remote control per second              |
/// | 1-2  | uint16 | good packets from the remote control per second, big-endian |
/// | 3    | uint8  | flags                                                       |
/// | 4-   | char[] | text of the most important warning, null-terminated         |
struct Status : Raw
{
    /// Frame type of the status, which the specification does not define
    static constexpr FrameType frame_type{0x2E};

    /// Size with an empty text
    static constexpr std::size_t min_size = 5;

    static constexpr std::uint8_t connected_flag = 0x01; ///< Radio link to the receiver
    static constexpr std::uint8_t armed_flag = 0x08;     ///< Armed by the remote control

    /// @param message  received message
    explicit Status(const Raw &message) : Raw(message) {}

    /// @return whether the message contains a status; otherwise, the functions below must not be
    ///         used
    bool
    is_valid() const
    {
        return type == frame_type && payload.size() >= min_size;
    }

    /// @return bad packets from the remote control per second
    int
    bad_packets() const
    {
        return payload[0];
    }

    /// @return good packets from the remote control per second
    int
    good_packets() const
    {
        return payload[1] << 8 | payload[2];
    }

    /// @return whether the radio link to the receiver is connected
    bool
    connected() const
    {
        return (payload[3] & connected_flag) != 0;
    }

    /// @return whether the remote control has armed the transmitter
    bool
    armed() const
    {
        return (payload[3] & armed_flag) != 0;
    }

    /// @return the most important warning; empty if there is none
    std::string
    warning() const
    {
        const std::vector<std::uint8_t>::const_iterator begin = payload.begin() + 4;
        return {begin, std::find(begin, payload.end(), 0)};
    }
};

/// 0x7A: Asks a receiver or transmitter for its binding ID.
struct BindingIdRequest : MspRequest
{
    /// Number of bytes between the function and the checksum
    static constexpr std::uint8_t size = 1;

    /// MSP function for the settings of ExpressLRS receivers and transmitters
    static constexpr std::uint8_t function = 0x2D;

    /// Setting that contains the binding ID
    static constexpr std::uint8_t setting = 0x00;

    /// XOR of all bytes above
    static constexpr std::uint8_t checksum = size ^ function ^ setting;

    /// @param device  address of the receiver or transmitter
    explicit BindingIdRequest(Address device)
    {
        route = {device, Address::FlightController};
        start = true;
        data = {size, function, setting, checksum};
    }
};

/// 0x7B: Answer to BindingIdRequest. Memory layout of the data:
///
/// | Byte | Type     | Content                                                     |
/// |------|----------|-------------------------------------------------------------|
/// | 0    | uint8    | size: number of bytes between the function and the checksum |
/// | 1    | uint8    | MSP function, the same as in the request                    |
/// | 2    | uint8    | setting, the same as in the request                         |
/// | 3-8  | uint8[6] | binding ID                                                  |
/// | 9    | uint8    | checksum: XOR of all bytes above                            |
struct BindingIdResponse : MspResponse
{
    /// 1 byte for the setting and 6 bytes for the binding ID
    static constexpr std::uint8_t size = 7;

    /// Number of all bytes
    static constexpr std::size_t data_size = 10;

    /// @param response  received message
    explicit BindingIdResponse(const MspResponse &response) : MspResponse(response) {}

    /// @return whether the message contains a binding ID; otherwise, id() must not be used
    bool
    is_valid() const
    {
        return data.size() >= data_size && data[0] == size &&
               data[1] == BindingIdRequest::function && data[2] == BindingIdRequest::setting;
    }

    /// Receivers that were bound by radio only know the last 4 bytes, the others are 0.
    ///
    /// @return the binding ID
    std::array<std::uint8_t, 6>
    id() const
    {
        return {data[3], data[4], data[5], data[6], data[7], data[8]};
    }
};

} // namespace crsf::message::elrs
