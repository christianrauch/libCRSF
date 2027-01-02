#include "crsf/connection.hpp"

#include "frame.hpp"
#include "messages.hpp"
#include "serial_port.hpp"

#include <algorithm>

namespace crsf
{

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

namespace
{

/// @param timeout  duration from now on; without it, there is no deadline
/// @return the time at which the timeout ends
std::optional<Clock::time_point>
to_deadline(std::optional<milliseconds> timeout)
{
    return timeout.transform([](milliseconds duration) { return Clock::now() + duration; });
}

} // namespace

struct Connection::Impl
{
    SerialPort port;
    std::string device;
    FrameParser parser{};
    Clock::time_point last_data{};

    Result<Frame>
    receive_frame(std::optional<Clock::time_point> deadline);
};

Connection::Connection(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

Connection::Connection(Connection &&) noexcept = default;

Connection &
Connection::operator=(Connection &&) noexcept = default;

Connection::~Connection() = default;

Result<Connection>
Connection::open(const std::string &device, std::uint32_t baud_rate)
{
    if (!device.empty())
    {
        return SerialPort::open(device, baud_rate)
            .transform(
                [&device](SerialPort port)
                { return Connection(std::unique_ptr<Impl>(new Impl{std::move(port), device})); });
    }

    std::error_code error;
    bool opened = false;
    for (const std::string &name : serial_ports())
    {
        Result<Connection> connection = open(name, baud_rate);
        if (connection)
        {
            opened = true;
            if (connection->has_crsf())
            {
                return connection;
            }
        }
        else if (!error)
        {
            error = connection.error();
        }
    }
    if (error && !opened)
    {
        return std::unexpected(error);
    }
    return std::unexpected(Errc::no_device);
}

bool
Connection::has_crsf()
{
    constexpr int required = 2;
    int messages = 0;
    const Clock::time_point deadline = Clock::now() + search_time;
    while (Clock::now() < deadline)
    {
        const Result<Message> message =
            receive(std::chrono::ceil<milliseconds>(deadline - Clock::now()));
        if (message)
        {
            if (!std::holds_alternative<message::Raw>(*message) && ++messages == required)
            {
                return true;
            }
        }
        else if (message.error().category() != error_category())
        {
            return false;
        }
    }
    return false;
}

Result<void>
Connection::send(const Message &message)
{
    return serialise(message)
        .and_then(build_frame)
        .and_then([this](const std::vector<std::uint8_t> &bytes)
                  { return impl_->port.write(bytes); });
}

const std::string &
Connection::device() const
{
    return impl_->device;
}

Result<std::uint32_t>
Connection::baud_rate() const
{
    return impl_->port.baud_rate();
}

const Connection::Statistics &
Connection::statistics() const
{
    return impl_->parser.statistics();
}

Result<Frame>
Connection::Impl::receive_frame(std::optional<Clock::time_point> deadline)
{
    for (;;)
    {
        if (std::optional<Frame> frame = parser.next())
        {
            return *std::move(frame);
        }

        std::optional<milliseconds> wait;
        if (deadline)
        {
            wait = std::max(milliseconds(0),
                            std::chrono::ceil<milliseconds>(*deadline - Clock::now()));
        }
        if (parser.pending() > 0)
        {
            wait = std::min(wait.value_or(frame_gap), frame_gap);
        }

        const Result<std::span<const std::uint8_t>> data = port.read_some(wait);
        if (data)
        {
            last_data = Clock::now();
            parser.feed(*data);
            continue;
        }
        if (data.error() != Errc::timeout)
        {
            // Nothing more will arrive, so deliver what was received before.
            while (parser.pending() > 0)
            {
                parser.discard_byte();
                if (std::optional<Frame> frame = parser.next())
                {
                    return *std::move(frame);
                }
            }
            return std::unexpected(data.error());
        }
        // The rest of an incomplete frame will not arrive anymore, or it was
        // noise that looks like one and hides a complete frame behind it.
        if (parser.pending() > 0 && Clock::now() - last_data >= frame_gap)
        {
            parser.discard_byte();
            continue;
        }
        if (deadline && Clock::now() >= *deadline)
        {
            return std::unexpected(Errc::timeout);
        }
    }
}

Result<Message>
Connection::receive(std::optional<milliseconds> timeout)
{
    return impl_->receive_frame(to_deadline(timeout)).and_then(deserialise);
}

Result<Message>
Connection::receive_if(std::optional<FrameType> type, bool (*wanted)(const Message &),
                       std::optional<milliseconds> timeout)
{
    const std::optional<Clock::time_point> deadline = to_deadline(timeout);
    for (;;)
    {
        const Result<Frame> frame = impl_->receive_frame(deadline);
        if (!frame)
        {
            return std::unexpected(frame.error());
        }
        if (!type || frame->type == *type)
        {
            Result<Message> message = deserialise(*frame);
            if (!message || wanted(*message))
            {
                return message;
            }
        }
    }
}

} // namespace crsf
