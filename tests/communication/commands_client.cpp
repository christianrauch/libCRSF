// Sends direct commands to commands_server.cpp and checks the responses.
#include "communication.hpp"

#include <chrono>

using namespace crsf;
using namespace std::chrono_literals;

constexpr std::uint8_t max_model = 63;

int
main(int argc, char **argv)
{
    REQUIRE(argc == 2);
    Connection connection = Connection::open(argv[1]).value();
    wait_for_communication(connection);

    // Send a command and wait for the response of the server
    const auto send = [&connection](const command::Command &command)
    {
        REQUIRE(connection.send(message::Command{{{receiver, host}}, command}));
        const Result<message::Command> reply = connection.receive<message::Command>(10s);
        REQUIRE(reply);
        REQUIRE(reply->route.destination == host && reply->route.origin == receiver);
        return reply->command;
    };

    // The server acknowledges the command to bind with a text
    const command::Ack bound = std::get<command::Ack>(send(command::ReceiverBind{}));
    REQUIRE(bound.command_id == 0x10 && bound.subcommand_id == 0x01);
    REQUIRE(bound.action == 1);
    REQUIRE(bound.information == "Binding");

    // Select a valid and an invalid model, the server has to keep the valid one
    REQUIRE(std::get<command::Ack>(send(command::SelectModel{{}, 7})).action == 1);
    REQUIRE(std::get<command::Ack>(send(command::SelectModel{{}, max_model + 1})).action == 0);
    REQUIRE(std::get<command::ModelReply>(send(command::QueryModel{})).model == 7);

    // The server runs until it receives a heartbeat
    REQUIRE(connection.send(message::Heartbeat{}));
    return EXIT_SUCCESS;
}
