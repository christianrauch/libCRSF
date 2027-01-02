#pragma once

#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

/// Virtual serial port, which does not exist on Windows. What is written to
/// `master` can be received from `device`, also if it is not a valid frame.
struct PseudoTerminal
{
    int master;
    std::string device;

    PseudoTerminal() : master(::posix_openpt(O_RDWR | O_NOCTTY))
    {
        if (master < 0 || ::grantpt(master) < 0 || ::unlockpt(master) < 0)
        {
            throw std::runtime_error("cannot create a pseudo terminal");
        }
        device = ::ptsname(master);
    }

    PseudoTerminal(const PseudoTerminal &) = delete;

    PseudoTerminal &
    operator=(const PseudoTerminal &) = delete;

    ~PseudoTerminal() { unplug(); }

    /// Sends data to the device.
    ///
    /// @param data  bytes to send
    /// @return whether all data was written
    bool
    write(const std::vector<std::uint8_t> &data) const
    {
        return ::write(master, data.data(), data.size()) == static_cast<ssize_t>(data.size());
    }

    /// Lets all further reads from the device fail.
    void
    unplug()
    {
        if (master >= 0)
        {
            ::close(master);
        }
        master = -1;
    }
};
