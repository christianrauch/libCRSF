#pragma once

#include <array>
#include <string>

#ifdef _WIN32

/// Two connected serial ports. Windows cannot create them without a driver, so these
/// exist already.
struct VirtualSerialLine
{
    std::array<std::string, 2> devices{CRSF_TEST_PORT_A, CRSF_TEST_PORT_B};
};

#else

#include "pseudo_terminal.hpp"

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <stop_token>
#include <system_error>
#include <thread>
#include <vector>

/// Two virtual serial ports that are connected like by a null modem cable. Each of them
/// can only be opened once, because its lock remains.
class VirtualSerialLine
{
public:
    VirtualSerialLine()
        : devices{ends_[0].terminal.device, ends_[1].terminal.device},
          thread_([this](const std::stop_token &stop) { run(stop); })
    {
    }

private:
    struct End
    {
        PseudoTerminal terminal;
        int port;                   ///< Kept open, so that no data is lost
        std::vector<char> outgoing; ///< Data on its way to this end

        End() : port(check(::open(terminal.device.c_str(), O_RDWR | O_NOCTTY | O_CLOEXEC)))
        {
            check(::fcntl(terminal.master, F_SETFL, O_RDWR | O_NONBLOCK));
            check(::fcntl(terminal.master, F_SETFD, FD_CLOEXEC));
            // Raw mode from the beginning, otherwise early data would be echoed.
            termios settings{};
            check(::tcgetattr(port, &settings));
            ::cfmakeraw(&settings);
            check(::tcsetattr(port, TCSANOW, &settings));
        }

        End(const End &) = delete;

        End &
        operator=(const End &) = delete;

        ~End() { ::close(port); }
    };

    static int
    check(int result)
    {
        if (result < 0)
        {
            throw std::system_error(errno, std::system_category(), "virtual serial line");
        }
        return result;
    }

    /// Passes data on until the object is destroyed.
    void
    run(const std::stop_token &stop)
    {
        while (!stop.stop_requested())
        {
            std::array<pollfd, 2> descriptors;
            for (std::size_t i = 0; i < 2; ++i)
            {
                const short events = ends_[i].outgoing.empty() ? POLLIN : POLLIN | POLLOUT;
                descriptors[i] = {ends_[i].terminal.master, events, 0};
            }
            ::poll(descriptors.data(), descriptors.size(), 10);
            for (std::size_t i = 0; i < 2; ++i)
            {
                if (descriptors[i].revents & POLLIN)
                {
                    receive(ends_[i], ends_[1 - i].outgoing);
                }
                if (descriptors[i].revents & POLLOUT)
                {
                    send(ends_[i]);
                }
            }
        }
    }

    static void
    receive(const End &from, std::vector<char> &data)
    {
        std::array<char, 1024> buffer;
        const ssize_t count = ::read(from.terminal.master, buffer.data(), buffer.size());
        if (count > 0)
        {
            data.insert(data.end(), buffer.begin(), buffer.begin() + count);
        }
    }

    static void
    send(End &to)
    {
        // Small pieces, so that frames arrive fragmented.
        const std::size_t size = std::min<std::size_t>(to.outgoing.size(), 7);
        const ssize_t count = ::write(to.terminal.master, to.outgoing.data(), size);
        if (count > 0)
        {
            to.outgoing.erase(to.outgoing.begin(), to.outgoing.begin() + count);
        }
    }

    std::array<End, 2> ends_;

public:
    const std::array<std::string, 2> devices;

private:
    std::jthread thread_; ///< Last member, so that it ends before the others are destroyed.
};

#endif
