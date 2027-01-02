#include "commands.hpp"

#include "codec_helpers.hpp"
#include "crc.hpp"
#include "reader.hpp"
#include "writer.hpp"

namespace crsf
{
namespace command
{
namespace
{

template <class Ar, class T>
    requires std::is_empty_v<T>
void
codec(Ar &, T &)
{
}

template <class Ar, class T>
    requires requires(T &c) { c.data; }
void
codec(Ar &ar, T &c)
{
    ar.rest(c.data);
}

template <class Ar>
void
hsv(Ar &ar, Ref<Ar, Hsv> c)
{
    std::uint32_t bits = 0;
    if constexpr (!Ar::reading)
    {
        ar.check(c.hue < 512 && c.saturation < 128);
        bits = std::uint32_t{c.hue} << 15 | std::uint32_t{c.saturation} << 8 | c.value;
    }
    ar.u24(bits);
    if constexpr (Ar::reading)
    {
        c.hue = static_cast<std::uint16_t>(bits >> 15);
        c.saturation = bits >> 8 & 0x7F;
        c.value = bits & 0xFF;
    }
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, BluetoothEnable> c)
{
    ar(c.enable);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, OsdButtons> c)
{
    ar(c.buttons);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, VtxSetFrequency> c)
{
    ar(c.frequency_mhz);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, VtxPitModeOnPowerUp> c)
{
    pit_mode(ar, c);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, VtxSetDynamicPower> c)
{
    ar(c.power_dbm);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, VtxSetPower> c)
{
    ar(c.power_dbm);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, LedColour> c)
{
    hsv(ar, c.colour);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, LedPulse> c)
{
    ar(c.duration_ms);
    hsv(ar, c.start);
    hsv(ar, c.stop);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, LedBlink> c)
{
    ar(c.interval);
    hsv(ar, c.start);
    hsv(ar, c.stop);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, LedShift> c)
{
    ar(c.interval);
    hsv(ar, c.colour);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, SpeedProposal> c)
{
    ar(c.port_id, c.baud_rate);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, SpeedResponse> c)
{
    ar(c.port_id, c.accepted);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, SelectModel> c)
{
    ar(c.model);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, ModelReply> c)
{
    ar(c.model);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, Subscribe> c)
{
    ar(c.frame_type, c.max_interval_ms);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, Unsubscribe> c)
{
    ar(c.frame_type);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, ScreenPopup> c)
{
    ar.string(c.header);
    ar.string(c.message);
    ar(c.max_timeout_s, c.close_button);

    const auto selection_values = [&ar](Ref<Ar, PopupSelection> s)
    {
        ar(s.value, s.min, s.max, s.default_value);
        ar.string(s.unit);
    };
    if constexpr (Ar::reading)
    {
        std::string text;
        ar.tail_string(text);
        if (!text.empty())
        {
            c.selection.emplace().text = std::move(text);
            selection_values(*c.selection);
        }
        ar.tail_string(c.possible_values);
    }
    else
    {
        if (c.selection)
        {
            ar.check(!c.selection->text.empty());
            ar.string(c.selection->text);
            selection_values(*c.selection);
        }
        else if (!c.possible_values.empty())
        {
            ar.string({}); // marks the selection as absent
        }
        if (!c.possible_values.empty())
        {
            ar.string(c.possible_values);
        }
    }
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, ScreenSelection> c)
{
    ar(c.value, c.accepted);
}

template <class Ar>
void
codec(Ar &ar, Ref<Ar, Ack> c)
{
    ar(c.command_id, c.subcommand_id, c.action);
    ar.tail_string(c.information);
}

constexpr std::uint8_t ack_id = 0xFF;

/// Decodes a command of a known type.
///
/// @param id          identifier of the command
/// @param subcommand  identifier of the subcommand
/// @param ar          data starting with the subcommand
/// @param command     where to store the command
/// @return whether the type is known
bool
decode_known(std::uint8_t id, std::uint8_t subcommand, Reader &ar, Command &command)
{
    return find_type<Command>(
        [&]<class T>()
        {
            if constexpr (!std::same_as<T, Raw> && !std::same_as<T, Ack>)
            {
                if (T::command_id != id || T::subcommand_id != subcommand)
                {
                    return false;
                }
                ar.tag(subcommand);
                codec(ar, command.emplace<T>());
                return true;
            }
            return false;
        });
}

} // namespace
} // namespace command

namespace
{

/// @param data   payload of the command without its CRC
/// @param route  route of the command
/// @return the inner CRC, which also covers the frame type and the route
std::uint8_t
inner_crc(std::span<const std::uint8_t> data, Route route)
{
    const std::uint8_t header[] = {
        static_cast<std::uint8_t>(FrameType::Command),
        static_cast<std::uint8_t>(route.destination),
        static_cast<std::uint8_t>(route.origin),
    };
    return crc8<0xBA>(data, crc8<0xBA>(header));
}

} // namespace

Result<std::vector<std::uint8_t>>
encode_command(const message::Command &message)
{
    Writer ar;
    std::visit(
        [&ar]<class T>(const T &command)
        {
            if constexpr (std::same_as<T, command::Ack>)
            {
                ar.tag(command::ack_id);
            }
            else if constexpr (std::same_as<T, command::Raw>)
            {
                ar.tag(command.command_id);
            }
            else
            {
                ar.tag(T::command_id);
                ar.tag(T::subcommand_id);
            }
            command::codec(ar, command);
        },
        message.command);
    if (!ar.ok())
    {
        return std::unexpected(Errc::invalid_value);
    }
    std::vector<std::uint8_t> payload = ar.take();
    payload.push_back(inner_crc(payload, message.route));
    return payload;
}

Result<message::Command>
decode_command(const Frame &frame)
{
    const std::span<const std::uint8_t> payload = frame.payload;
    if (payload.size() < 2)
    {
        return std::unexpected(Errc::malformed_payload);
    }
    if (inner_crc(payload.first(payload.size() - 1), *frame.route) != payload.back())
    {
        return std::unexpected(Errc::command_crc_mismatch);
    }

    const std::uint8_t id = payload.front();
    const std::span<const std::uint8_t> data = payload.subspan(1, payload.size() - 2);
    message::Command message{{*frame.route}, {}};
    Reader ar(data);
    if (id == command::ack_id)
    {
        command::codec(ar, message.command.emplace<command::Ack>());
    }
    else if (data.empty() || !command::decode_known(id, data.front(), ar, message.command))
    {
        message.command = command::Raw{id, {data.begin(), data.end()}};
    }
    if (!ar.ok())
    {
        return std::unexpected(Errc::malformed_payload);
    }
    return message;
}

} // namespace crsf
