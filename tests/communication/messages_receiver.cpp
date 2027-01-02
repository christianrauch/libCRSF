// Receives all sample messages from messages_sender.cpp.
#include "communication.hpp"
#include "comparison.hpp"
#include "samples.hpp"

#include <chrono>
#include <iostream>

using namespace crsf;

int
main(int argc, char **argv)
{
    REQUIRE(argc == 2);
    Connection connection = Connection::open(argv[1]).value();
    wait_for_communication(connection);

    // The sender sends the same samples in the same order
    for (const Message &expected : samples::messages())
    {
        std::cout << to_string(frame_type(expected)) << std::endl;
        const Result<Message> message = connection.receive(std::chrono::seconds(10));
        REQUIRE(message);
        REQUIRE(comparison::equal(*message, expected));
    }
    return EXIT_SUCCESS;
}
