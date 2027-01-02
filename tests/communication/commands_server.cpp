// Responds to the direct commands of commands_client.cpp.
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

    std::uint8_t model = 0;

    // Respond to each command, until the client sends a heartbeat
    for (;;)
    {
        // Expect a command to this device, or a heartbeat at the end
        const Result<Message> message = connection.receive(20s);
        REQUIRE(message);
        if (std::holds_alternative<message::Heartbeat>(*message))
        {
            return EXIT_SUCCESS;
        }
        const message::Command &request = std::get<message::Command>(*message);
        REQUIRE(request.route.destination == receiver);

        // Each response is sent back to the origin of the command
        message::Command reply;
        reply.route = {request.route.origin, receiver};
        if (std::holds_alternative<command::ReceiverBind>(request.command))
        {
            // ReceiverBind: respond with an Ack that contains a text
            reply.command = command::Ack{
                command::ReceiverBind::command_id,
                command::ReceiverBind::subcommand_id,
                1,
                "Binding",
            };
        }
        else if (std::holds_alternative<command::SelectModel>(request.command))
        {
            // SelectModel: respond with an Ack, which accepts or rejects the model
            const std::uint8_t requested = std::get<command::SelectModel>(request.command).model;
            const bool valid = requested <= max_model;
            if (valid)
            {
                model = requested;
            }
            reply.command = command::Ack{
                command::SelectModel::command_id,
                command::SelectModel::subcommand_id,
                static_cast<std::uint8_t>(valid ? 1 : 0),
                "",
            };
        }
        else
        {
            // QueryModel: respond with a ModelReply, which contains the selected model
            REQUIRE(std::holds_alternative<command::QueryModel>(request.command));
            reply.command = command::ModelReply{{}, model};
        }
        REQUIRE(connection.send(reply));
    }
}
