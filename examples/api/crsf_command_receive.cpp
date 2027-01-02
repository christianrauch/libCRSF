#include <crsf/crsf.hpp>

#include <chrono>
#include <iostream>

int
main(int argc, char **argv)
{
    // Without an argument, search for a serial port with a CRSF device
    crsf::Result<crsf::Connection> connection = crsf::Connection::open(argc > 1 ? argv[1] : "");
    if (!connection) { return 1; }

    const crsf::Result<crsf::message::Command> request =
        connection->receive<crsf::message::Command>(std::chrono::seconds(2));
    if (!request) { return 1; }
    if (!std::holds_alternative<crsf::command::ReceiverBind>(request->command)) { return 1; }
    std::cout << "Bind" << std::endl;

    // Acknowledge the command to its origin
    crsf::message::Command reply;
    reply.route = {.destination = request->route.origin, .origin = crsf::Address::Receiver};
    reply.command = crsf::command::Ack{
        .command_id = crsf::command::ReceiverBind::command_id,
        .subcommand_id = crsf::command::ReceiverBind::subcommand_id,
        .action = 1,
        .information = "Binding",
    };
    if (!connection->send(reply)) { return 1; }
}
