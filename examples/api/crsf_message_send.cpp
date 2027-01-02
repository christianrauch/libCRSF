#include <crsf/crsf.hpp>

int
main(int argc, char **argv)
{
    // Without an argument, search for a serial port with a CRSF device
    crsf::Result<crsf::Connection> connection = crsf::Connection::open(argc > 1 ? argv[1] : "");
    if (!connection) { return 1; }

    const crsf::message::Gps gps{.latitude = 51.4779, .longitude = 0, .heading = 90};
    if (!connection->send(gps)) { return 1; }
}
