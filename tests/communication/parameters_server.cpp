// Provides parameters to parameters_client.cpp.
#include "communication.hpp"

#include <chrono>
#include <string>

using namespace crsf;
using namespace std::chrono_literals;

// Parameter numbers, the same as in parameters_client.cpp
constexpr std::uint8_t folder = 1, level = 2, mode = 3, name = 4, fixed = 5, action = 6,
                       version = 7;

int
main(int argc, char **argv)
{
    REQUIRE(argc == 2);
    Connection connection = Connection::open(argv[1]).value();
    wait_for_communication(connection);

    // A list of options that is too long for one chunk, with an empty option
    std::string options = "First;";
    for (int i = 0; i < 30; ++i)
    {
        options += ";Option " + std::to_string(i);
    }

    message::DeviceInfo info;
    info.route.origin = receiver;
    info.name = "Server";
    ParameterServer server(
        connection, info,
        {
            {folder, {0, false, "Folder", parameter::Folder{}}},
            {level, {folder, false, "Level", parameter::Float{{}, 10, 0, 100, 5, 1, 0.5, "W"}}},
            {mode, {folder, true, "Mode", parameter::TextSelection{{}, options, 3, 0, 31, 0, ""}}},
            {name, {0, false, "Name", parameter::String{{}, "abc", 10}}},
            {fixed, {0, false, "Fixed", parameter::Int8{{}, -1, -5, 5, 0, ""}}},
            {action, {0, false, "Action", parameter::Command{}}},
            {version, {0, false, "Version", parameter::Info{{}, "1"}}},
        });

    // Reject all values of one parameter, although they are within its limits
    server.set_write_handler([](std::uint8_t number, const ParameterValue &)
                             { return number != fixed; });

    // Ask for a confirmation after the start, and finish at the second poll
    int starts = 0;
    int polls = 0;
    server.set_command_handler(
        [&](std::uint8_t number, parameter::CommandStatus request) -> parameter::Command
        {
            using enum parameter::CommandStatus;
            REQUIRE(number == action);
            switch (request)
            {
            case Start:
                ++starts;
                return {
                    {},
                    ConfirmationNeeded,
                    100ms,
                    "Really? This text makes the entry span several chunks.",
                };
            case Confirm:
                polls = 0;
                return {{}, Progress, 100ms, "Running"};
            case Poll:
                ++polls;
                return polls < 2 ? parameter::Command{{}, Progress, 100ms, "Running"}
                                 : parameter::Command{{}, Ready, 0ms, "Done"};
            default:
                return {{}, Ready, 0ms, "Cancelled"};
            }
        });

    // Respond to the client, until it sends a heartbeat
    for (;;)
    {
        const Result<Message> message = connection.receive(20s);
        REQUIRE(message);
        const Result<bool> handled = server.handle(*message);
        REQUIRE(handled);
        if (std::holds_alternative<message::Heartbeat>(*message))
        {
            REQUIRE(!*handled);   // not a message for the ParameterServer
            REQUIRE(starts == 2); // no command was started twice
            return EXIT_SUCCESS;
        }
    }
}
