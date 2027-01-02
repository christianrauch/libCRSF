// Shows the values that a CRSF receiver streams over a serial port in a
// terminal view that is updated in place. It only sends requests for the status of
// an ExpressLRS transmitter, which change nothing.
#include "common.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <format>
#include <map>
#include <string>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace crsf;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

volatile std::sig_atomic_t stop = 0;

struct Arguments
{
    std::string device;
    std::uint32_t baud_rate = default_baud_rate;
    unsigned duration_s = 0; ///< 0 = until interrupted
};

constexpr const char *usage =
    "usage: crsf_messages_read [serial device] [options]\n"
    "  serial device      default: the first port with a CRSF device\n"
    "  --baud <rate>      baud rate (default 420000, as used by ExpressLRS)\n"
    "  --duration <s>     stop after this time (default: run until Ctrl-C)";

bool
parse_arguments(int argc, char **argv, Arguments &arguments)
{
    for (int i = 1; i < argc; ++i)
    {
        const std::string_view argument = argv[i];
        if (argument == "--baud" && i + 1 < argc)
        {
            if (!parse_number(argv[++i], arguments.baud_rate))
            {
                return false;
            }
        }
        else if (argument == "--duration" && i + 1 < argc)
        {
            if (!parse_number(argv[++i], arguments.duration_s))
            {
                return false;
            }
        }
        else if (!argument.starts_with("-") && arguments.device.empty())
        {
            arguments.device = argument;
        }
        else
        {
            return false;
        }
    }
    return true;
}

/// Full-screen terminal view. Restores the previous content when destroyed.
/// Draws nothing if the output is not a terminal.
class Screen
{
public:
    static constexpr std::chrono::milliseconds draw_interval{50};

    Screen()
    {
#ifdef _WIN32
        // Older Windows consoles interpret control sequences only on request.
        const HANDLE output = ::GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        active_ = ::GetConsoleMode(output, &mode) &&
                  ::SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
        active_ = ::isatty(STDOUT_FILENO) != 0;
#endif
        if (active_)
        {
            std::cout
                << "\x1b[?1049h\x1b[?25l\x1b[?7l"; // alternate screen, no cursor, no line wrap
        }
    }

    ~Screen()
    {
        if (active_)
        {
            std::cout << "\x1b[?7h\x1b[?25h\x1b[?1049l" << std::flush;
        }
    }

    Screen(const Screen &) = delete;

    Screen &
    operator=(const Screen &) = delete;

    void
    draw(std::string_view content)
    {
        if (!active_)
        {
            return;
        }
        // Overwriting instead of clearing the screen first avoids flicker.
        std::string output = "\x1b[H";
        for (const char c : content)
        {
            if (c == '\n')
            {
                output += "\x1b[K";
            }
            output += c;
        }
        std::cout << output << "\x1b[J" << std::flush;
    }

private:
    bool active_ = false;
};

struct TypeStatistics
{
    std::size_t count = 0;
    std::size_t count_at_update = 0;
    double rate = 0; ///< Hz, during the last update interval
};

/// Latest channels, link statistics and status of the transmitter, and the counters of all
/// messages.
struct State
{
    static constexpr std::chrono::milliseconds rate_interval{1000};

    /// Receivers stop sending channels when the radio link is lost.
    static constexpr std::chrono::milliseconds signal_timeout{1000};

    /// Time after which a status is outdated. It is requested every second.
    static constexpr std::chrono::milliseconds status_timeout{3000};

    std::optional<message::RcChannels> channels;
    std::optional<message::LinkStatistics> link;
    std::optional<message::elrs::Status> status;
    std::map<FrameType, TypeStatistics> types;
    Clock::time_point last_channels;
    Clock::time_point last_status;
    Clock::time_point last_rate_update = Clock::now();
    std::size_t undecodable = 0;

    void
    add(const Message &message)
    {
        ++types[frame_type(message)].count;
        if (const message::RcChannels *rc = std::get_if<message::RcChannels>(&message))
        {
            channels = *rc;
            last_channels = Clock::now();
        }
        else if (const message::LinkStatistics *statistics =
                     std::get_if<message::LinkStatistics>(&message))
        {
            link = *statistics;
        }
        else if (const message::Raw *raw = std::get_if<message::Raw>(&message))
        {
            const message::elrs::Status received(*raw);
            if (received.is_valid())
            {
                status = received;
                last_status = Clock::now();
            }
        }
    }

    void
    update_rates()
    {
        const std::chrono::duration<double> elapsed = Clock::now() - last_rate_update;
        if (elapsed < rate_interval)
        {
            return;
        }
        for (auto &[type, statistics] : types)
        {
            statistics.rate = static_cast<double>(statistics.count - statistics.count_at_update) /
                              elapsed.count();
            statistics.count_at_update = statistics.count;
        }
        last_rate_update = Clock::now();
    }
};

std::string
bar(double value, double min, double max, std::size_t width)
{
    const double fraction = std::clamp((value - min) / (max - min), 0.0, 1.0);
    std::string text(width, '.');
    std::fill_n(text.begin(), std::lround(fraction * static_cast<double>(width)), '#');
    return text;
}

/// Describes the use of a channel by ExpressLRS itself. With full resolution packet
/// rates it depends on the switch mode, which receivers do not report.
///
/// @param index  index of the channel, starting at 0
/// @param link   latest link statistics with the packet rate
/// @return the use of the channel; empty if there is none or it is unknown
std::string_view
channel_label(std::size_t index, const std::optional<message::LinkStatistics> &link)
{
    const std::optional<message::ExpressLrsPacketRate> rate =
        link ? link->expresslrs_packet_rate() : std::nullopt;
    if (!rate || rate->full_resolution)
    {
        return "";
    }
    switch (index + 1)
    {
    case 5:
    case 14:
        return "arm";
    case 15:
        return "LQ";
    case 16:
        return "RSSI";
    default:
        return "";
    }
}

std::string
channel_text(const State &state, std::size_t index)
{
    const double us = state.channels->channels[index];
    if (us == message::RcChannels::expresslrs_no_value)
    {
        return std::format("{:>2} {:<32}", index + 1, "not transmitted");
    }
    return std::format("{:>2} {:4.0f} us [{}] {:<4}", index + 1, us, bar(us, 988, 2012, 18),
                       channel_label(index, state.link));
}

std::string
render_link(const message::LinkStatistics &link)
{
    std::string text = std::format("Uplink    LQ {:3} % [{}]  RSSI {:4} / {:4} dBm  SNR {:3} dB\n",
                                   link.up_link_quality, bar(link.up_link_quality, 0, 100, 18),
                                   link.up_rssi_ant1, link.up_rssi_ant2, link.up_snr);
    // Receivers do not know the downlink.
    if (link.down_rssi == 0 && link.down_link_quality == 0)
    {
        text += "Downlink  not reported\n";
    }
    else
    {
        text += std::format("Downlink  LQ {:3} % [{}]  RSSI {:4} dBm         SNR {:3} dB\n",
                            link.down_link_quality, bar(link.down_link_quality, 0, 100, 18),
                            link.down_rssi, link.down_snr);
    }
    const std::optional<message::ExpressLrsPacketRate> rate = link.expresslrs_packet_rate();
    const std::optional<unsigned> power = link.up_rf_power_mw();
    return text + std::format("Radio     {}, transmit power {}, antenna {}\n",
                              rate ? std::format("{} ({})", rate->name, rate->band)
                                   : std::format("unknown packet rate {}", link.rf_profile),
                              power ? std::format("{} mW", *power) : "unknown",
                              link.active_antenna);
}

std::string
render_status(const State &state)
{
    if (!state.status || Clock::now() - state.last_status > State::status_timeout)
    {
        return "Status    not reported\n";
    }
    const std::string warning = state.status->warning();
    return std::format("Status    {}, {}, packets {} good / {} bad per s, warning: {}\n",
                       state.status->connected() ? "connected" : "not connected",
                       state.status->armed() ? "armed" : "not armed", state.status->good_packets(),
                       state.status->bad_packets(), warning.empty() ? "none" : warning);
}

/// Lists the rates of the received messages.
///
/// @param state      values to show
/// @param max_lines  highest number of lines to use
/// @return the lines
std::string
render_types(const State &state, std::size_t max_lines)
{
    constexpr std::size_t width = 80;
    std::string text;
    std::string line = "Received ";
    std::size_t lines = 1;
    std::size_t shown = 0;
    for (const auto &[type, statistics] : state.types)
    {
        const std::string entry = std::format(" {} {:.1f} Hz ", to_string(type), statistics.rate);
        // Leave space for the number of types that are not shown.
        if (line.size() + entry.size() > width - (lines == max_lines ? 10 : 0))
        {
            if (lines == max_lines)
            {
                line += std::format(" +{} more", state.types.size() - shown);
                break;
            }
            text += line + '\n';
            line = "         ";
            ++lines;
        }
        line += entry;
        ++shown;
    }
    return text + line + '\n';
}

/// Renders the complete view.
///
/// @param state   values to show
/// @param errors  counters of the connection
/// @param title   first line of the view
/// @return the lines of the view
std::string
render(const State &state, const Connection::Statistics &errors, const std::string &title)
{
    std::string header = title;
    std::string channels;
    if (state.channels)
    {
        const std::chrono::milliseconds age = std::chrono::duration_cast<std::chrono::milliseconds>(
            Clock::now() - state.last_channels);
        if (age > State::signal_timeout)
        {
            header += std::format("  ** NO SIGNAL for {} s **", age / 1s);
        }
        for (std::size_t i = 0; i < 8; ++i)
        {
            channels +=
                std::format("{}      {}\n", channel_text(state, i), channel_text(state, i + 8));
        }
    }
    else
    {
        channels = "Channels  waiting for data...\n";
    }

    return header + "\n\n" + channels + '\n' +
           (state.link ? render_link(*state.link) : "Uplink    waiting for data...\n") +
           render_status(state) + '\n' + render_types(state, 3) +
           std::format("Errors    {} CRC errors, {} discarded bytes, {} undecodable frames\n",
                       errors.crc_errors, errors.discarded_bytes, state.undecodable);
}

Result<void>
run(Connection &connection, const Arguments &arguments, State &state, const std::string &title)
{
    constexpr std::chrono::milliseconds receive_timeout{20}; // keeps the view responsive
    constexpr std::chrono::milliseconds status_interval{1000};
    Screen screen;
    const Clock::time_point start = Clock::now();
    Clock::time_point next_draw = start;
    Clock::time_point next_status = start;
    while (!stop)
    {
        const Clock::time_point now = Clock::now();
        if (arguments.duration_s > 0 && now - start >= std::chrono::seconds(arguments.duration_s))
        {
            break;
        }
        if (now >= next_draw)
        {
            next_draw = now + Screen::draw_interval;
            state.update_rates();
            std::string text = render(state, connection.statistics(), title);
            text.pop_back(); // a final line break would scroll a small terminal
            screen.draw(text);
        }
        if (now >= next_status)
        {
            next_status = now + status_interval;
            if (const Result<void> sent = connection.send(message::elrs::StatusRequest()); !sent)
            {
                return std::unexpected(sent.error());
            }
        }

        const Result<Message> message = connection.receive(receive_timeout);
        if (message)
        {
            state.add(*message);
        }
        else if (message.error().category() != error_category())
        {
            return std::unexpected(message.error());
        }
        else if (message.error() != Errc::timeout)
        {
            ++state.undecodable;
        }
    }
    return {};
}

int
main(int argc, char **argv)
{
    Arguments arguments;
    if (!parse_arguments(argc, argv, arguments))
    {
        std::cerr << usage << std::endl;
        return EXIT_FAILURE;
    }
    std::signal(SIGINT, [](int) { stop = 1; });
    std::signal(SIGTERM, [](int) { stop = 1; });

    std::optional<Connection> connection = connect(arguments.device, arguments.baud_rate);
    if (!connection)
    {
        return EXIT_FAILURE;
    }
    const std::string title = std::format("{}, {} baud, Ctrl-C to stop", connection->device(),
                                          connection->baud_rate().value_or(arguments.baud_rate));

    State state;
    const Result<void> result = run(*connection, arguments, state, title);
    // The view disappears with the program, so leave the last values behind.
    std::cout << render(state, connection->statistics(), title);
    if (!result)
    {
        std::cerr << connection->device() << ": " << result.error().message() << std::endl;
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
