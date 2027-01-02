#include "frame.hpp"

#include "address.hpp"
#include "crc.hpp"

namespace crsf
{

Result<std::vector<std::uint8_t>>
build_frame(const Frame &frame)
{
    const bool extended = frame.route.has_value();
    if (frame.payload.size() > (extended ? max_extended_payload : max_payload))
    {
        return std::unexpected(Errc::payload_too_large);
    }

    const std::size_t length = frame.payload.size() + (extended ? 4 : 2);
    std::vector<std::uint8_t> out;
    out.reserve(length + 2);
    out.push_back(static_cast<std::uint8_t>(frame.sync));
    out.push_back(static_cast<std::uint8_t>(length));
    out.push_back(static_cast<std::uint8_t>(frame.type));
    if (extended)
    {
        out.push_back(static_cast<std::uint8_t>(frame.route->destination));
        out.push_back(static_cast<std::uint8_t>(frame.route->origin));
    }
    out.insert(out.end(), frame.payload.begin(), frame.payload.end());
    out.push_back(crc8<0xD5>(std::span(out).subspan(2)));
    return out;
}

void
FrameParser::feed(std::span<const std::uint8_t> data)
{
    buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(position_));
    position_ = 0;
    buffer_.insert(buffer_.end(), data.begin(), data.end());
}

std::optional<Frame>
FrameParser::next()
{
    while (pending() > 0)
    {
        const std::span<const std::uint8_t> data =
            std::span<const std::uint8_t>(buffer_).subspan(position_);
        const Address sync = static_cast<Address>(data[0]);
        if (!is_known(sync))
        {
            discard_byte();
            continue;
        }
        if (data.size() < 2)
        {
            return std::nullopt;
        }

        const std::size_t length = data[1];
        if (length < 2 || length > max_frame_size - 2)
        {
            discard_byte();
            continue;
        }
        if (data.size() < length + 2)
        {
            return std::nullopt;
        }

        const std::span<const std::uint8_t> body = data.subspan(2, length - 1);
        if (crc8<0xD5>(body) != data[length + 1])
        {
            ++statistics_.crc_errors;
            discard_byte();
            continue;
        }

        Frame frame{sync, static_cast<FrameType>(body[0]), {}, {}};
        std::size_t header = 1;
        if (is_extended(frame.type))
        {
            if (body.size() < 3)
            { // no room for the addresses
                discard_byte();
                continue;
            }
            frame.route = Route{static_cast<Address>(body[1]), static_cast<Address>(body[2])};
            header = 3;
        }
        const std::span<const std::uint8_t> payload = body.subspan(header);
        frame.payload.assign(payload.begin(), payload.end());
        position_ += length + 2;
        ++statistics_.frames;
        return frame;
    }
    return std::nullopt;
}

void
FrameParser::discard_byte()
{
    ++position_;
    ++statistics_.discarded_bytes;
}

} // namespace crsf
