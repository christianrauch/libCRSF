#include <crsf/crsf.hpp>

#include <chrono>
#include <thread>

int
main(int argc, char **argv)
{
    // Without an argument, search for a serial port with a CRSF device
    crsf::Result<crsf::Connection> connection = crsf::Connection::open(argc > 1 ? argv[1] : "");
    if (!connection) { return 1; }

    // Enter binding mode. ExpressLRS does not acknowledge this command.
    crsf::message::Command bind;
    bind.route = {
        .destination = crsf::Address::Receiver,
        .origin = crsf::Address::FlightController,
    };
    bind.command = crsf::command::ReceiverBind{};
    if (!connection->send(bind)) { return 1; }
    std::this_thread::sleep_for(std::chrono::seconds(5));

    // Restart into the bootloader, which is a command of ExpressLRS
    if (!connection->send(crsf::message::elrs::Bootloader())) { return 1; }
}
