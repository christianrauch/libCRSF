#include <crsf/crsf.hpp>

#include <chrono>
#include <format>
#include <iostream>

int
main(int argc, char **argv)
{
    // Without an argument, search for a serial port with a CRSF device
    crsf::Result<crsf::Connection> connection = crsf::Connection::open(argc > 1 ? argv[1] : "");
    if (!connection) { return 1; }

    // Find the receiver and the transmitter
    crsf::ParameterClient client(*connection);
    const crsf::Result<std::vector<crsf::message::DeviceInfo>> devices = client.discover();
    if (!devices) { return 1; }

    for (const crsf::message::DeviceInfo &device : *devices)
    {
        // Ask the device for its binding ID
        const crsf::message::elrs::BindingIdRequest request(device.route.origin);
        if (!connection->send(request)) { return 1; }

        // Wait for the response, which only ExpressLRS devices send
        const crsf::Result<crsf::message::MspResponse> received =
            connection->receive<crsf::message::MspResponse>(std::chrono::seconds(2));
        if (!received) { continue; }
        const crsf::message::elrs::BindingIdResponse response(*received);
        if (!response.is_valid()) { continue; }
        std::cout << crsf::to_string(response.route.origin) << ":";
        for (const std::uint8_t byte : response.id())
        {
            std::cout << std::format(" {:02X}", byte);
        }
        std::cout << std::endl;
    }
}
