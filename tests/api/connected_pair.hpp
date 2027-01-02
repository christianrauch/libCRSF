#pragma once

#include "crsf/crsf.hpp"
#include "virtual_serial_line.hpp"

#include <chrono>
#include <functional>
#include <stop_token>
#include <thread>
#include <utility>

/// Both ends of a virtual serial line.
struct ConnectedPair
{
    VirtualSerialLine line;
    crsf::Connection host = crsf::Connection::open(line.devices[0]).value();
    crsf::Connection device = crsf::Connection::open(line.devices[1]).value();
};

/// Receives messages in a thread until it is destroyed.
///
/// @param device   connection to receive from; must outlive the thread
/// @param handler  called with each received message
/// @return the thread
inline std::jthread
run_device(crsf::Connection &device, std::function<void(const crsf::Message &)> handler)
{
    return std::jthread(
        [&device, handler = std::move(handler)](const std::stop_token &stop)
        {
            while (!stop.stop_requested())
            {
                if (const crsf::Result<crsf::Message> message =
                        device.receive(std::chrono::milliseconds(10)))
                {
                    handler(*message);
                }
            }
        });
}
