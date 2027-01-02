#include <crsf/crsf.hpp>

#include <iostream>

int
main(int argc, char **argv)
{
    // Without an argument, search for a serial port with a CRSF device
    crsf::Result<crsf::Connection> connection = crsf::Connection::open(argc > 1 ? argv[1] : "");
    if (!connection) { return 1; }

    // Wait for the channels of the remote control, other messages are dropped
    const crsf::Result<crsf::message::RcChannels> rc =
        connection->receive<crsf::message::RcChannels>();
    if (!rc) { return 1; }
    std::cout << "Channels 1 to 8 in us:";
    for (std::size_t i = 0; i < 8; ++i)
    {
        std::cout << " " << rc->channels[i];
    }
    std::cout << std::endl;

    // Wait for the quality of the radio link
    const crsf::Result<crsf::message::LinkStatistics> link =
        connection->receive<crsf::message::LinkStatistics>();
    if (!link) { return 1; }
    std::cout << "Link quality: " << int{link->up_link_quality} << " %" << std::endl;
}
