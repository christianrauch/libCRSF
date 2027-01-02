// Sends all sample messages to messages_receiver.cpp.
#include "communication.hpp"
#include "samples.hpp"

using namespace crsf;

int
main(int argc, char **argv)
{
    REQUIRE(argc == 2);
    Connection connection = Connection::open(argv[1]).value();
    wait_for_communication(connection);

    for (const Message &message : samples::messages())
    {
        REQUIRE(connection.send(message));
    }
    return EXIT_SUCCESS;
}
