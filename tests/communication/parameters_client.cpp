// Reads and changes the parameters of parameters_server.cpp.
#include "communication.hpp"

#include <chrono>
#include <string>
#include <vector>

using namespace crsf;
using namespace std::chrono_literals;

// Parameter numbers, the same as in parameters_server.cpp
constexpr std::uint8_t folder = 1, level = 2, mode = 3, name = 4, fixed = 5, action = 6,
                       version = 7;

int
main(int argc, char **argv)
{
    REQUIRE(argc == 2);
    Connection connection = Connection::open(argv[1]).value();
    wait_for_communication(connection);

    ParameterClient client(connection);
    // Ping the server, which responds with its name and number of parameters
    const std::vector<message::DeviceInfo> devices = client.discover(receiver, 20s).value();
    REQUIRE(devices.size() == 1);
    REQUIRE(devices[0].name == "Server");
    REQUIRE(devices[0].route.origin == receiver && devices[0].route.destination == host);
    REQUIRE(devices[0].parameters_total == version);

    // Request all parameters one by one, long ones in several chunks
    const ParameterTree tree = client.read_all(devices[0], 5s).value();
    REQUIRE(tree.missing.empty());
    REQUIRE(tree.parameters.size() == 8);
    REQUIRE(tree.parameters.at(0).name == "Server");
    REQUIRE(std::get<parameter::Folder>(tree.parameters.at(0).value).children ==
            (std::vector{folder, name, fixed, action, version}));
    REQUIRE(std::get<parameter::Folder>(tree.parameters.at(folder).value).children ==
            (std::vector{level, mode}));
    REQUIRE(tree.find("Folder/Mode") == mode);
    REQUIRE(tree.parameters.at(mode).hidden);

    // The server reports that there is no parameter after the last one
    REQUIRE(client.read(receiver, version + 1, 5s).error_or(std::error_code()) ==
            Errc::out_of_range);

    parameter::Float number = std::get<parameter::Float>(tree.parameters.at(level).value);
    REQUIRE(number.value == 10 && number.step_size == 0.5 && number.unit == "W");

    // The server confirms a write with its current value, which is still the old one if it
    // rejects the new one, here because it exceeds the maximum
    number.value = 25.5;
    REQUIRE(client.write(receiver, level, number, 5s));
    number.value = 100.1;
    REQUIRE(client.write(receiver, level, number, 5s).error_or(std::error_code()) ==
            Errc::value_rejected);
    REQUIRE(std::get<parameter::Float>(client.read(receiver, level, 5s)->value).value == 25.5);

    parameter::TextSelection selection =
        std::get<parameter::TextSelection>(tree.parameters.at(mode).value);
    REQUIRE(selection.selected() == "Option 1");
    REQUIRE(selection.select("Option 29"));
    REQUIRE(client.write(receiver, mode, selection, 5s));
    selection.value = 1; // an option without a text
    REQUIRE(client.write(receiver, mode, selection, 5s).error_or(std::error_code()) ==
            Errc::value_rejected);

    // A text with the maximum length and one that is too long
    REQUIRE(client.write(receiver, name, parameter::String{{}, "0123456789", 10}, 5s));
    REQUIRE(client.write(receiver, name, parameter::String{{}, "0123456789a", 10}, 5s)
                .error_or(std::error_code()) == Errc::value_rejected);
    REQUIRE(client.write(receiver, fixed, parameter::Int8{{}, 1, -5, 5, 0, ""}, 5s)
                .error_or(std::error_code()) == Errc::value_rejected); // by the handler

    // Start the command, confirm it when the server asks, and poll until it is finished
    std::string question;
    const Result<parameter::Command> finished = client.execute(
        receiver, action,
        [&question](const parameter::Command &command)
        {
            question = command.info;
            return true;
        },
        10s);
    REQUIRE(finished);
    REQUIRE(question.ends_with("several chunks."));
    REQUIRE(finished->info == "Done");

    // Without a handler for the question, the client cancels the command
    REQUIRE(client.execute(receiver, action, {}, 10s).error_or(std::error_code()) ==
            Errc::cancelled);

    // The server runs until it receives a heartbeat
    REQUIRE(connection.send(message::Heartbeat{}));
    return EXIT_SUCCESS;
}
