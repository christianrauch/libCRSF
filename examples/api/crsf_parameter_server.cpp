#include <crsf/crsf.hpp>

int
main(int argc, char **argv)
{
    // Without an argument, search for a serial port with a CRSF device
    crsf::Result<crsf::Connection> connection = crsf::Connection::open(argc > 1 ? argv[1] : "");
    if (!connection) { return 1; }

    crsf::message::DeviceInfo info;
    info.route.origin = crsf::Address::Receiver;
    info.name = "My receiver";

    constexpr std::uint8_t number = 1;
    const crsf::Parameter model{
        .name = "Model Id",
        .value = crsf::parameter::Uint8{.value = 0, .min = 0, .max = 63, .unit = ""},
    };
    crsf::ParameterServer server(*connection, info, {{number, model}});

    // Answer all requests for parameters and ignore other messages
    for (;;)
    {
        const crsf::Result<crsf::Message> message = connection->receive();
        if (!message) { return 1; }
        if (!server.handle(*message)) { return 1; }
    }
}
