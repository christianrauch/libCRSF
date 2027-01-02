#pragma once

// Common parts of the programs that communicate with another one:
//
//   <program> <serial device>

#include "crsf/crsf.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>

/// Ends the program with an error if a condition is not fulfilled.
#define REQUIRE(condition)                                                                         \
    do                                                                                             \
    {                                                                                              \
        if (!(condition))                                                                          \
        {                                                                                          \
            std::cerr << __FILE__ << ":" << __LINE__ << ": " #condition << std::endl;              \
            std::exit(EXIT_FAILURE);                                                               \
        }                                                                                          \
    } while (false)

constexpr crsf::Address host = crsf::Address::FlightController;
constexpr crsf::Address receiver = crsf::Address::Receiver;

/// Waits until the other process has opened its port, as a serial line loses
/// what is sent before. Afterwards, no message of this function is left over.
///
/// @param connection  connection to the other process
inline void
wait_for_communication(crsf::Connection &connection)
{
    using crsf::message::Heartbeat;
    constexpr std::int16_t hello = 1; // repeated until the other process is heard
    constexpr std::int16_t ready = 2; // sent once, as the last one
    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(20);
    std::int16_t received = 0;
    const auto receive = [&]
    {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        if (const crsf::Result<Heartbeat> heartbeat =
                connection.receive<Heartbeat>(std::chrono::milliseconds(50)))
        {
            received = heartbeat->origin_address;
        }
    };
    // Repeat the first message, as it is lost while the other port is closed
    while (received == 0)
    {
        REQUIRE(connection.send(Heartbeat{{}, hello}));
        receive();
    }
    // Tell the other process that it was heard, and skip its repetitions
    REQUIRE(connection.send(Heartbeat{{}, ready}));
    while (received != ready)
    {
        receive();
    }
}
