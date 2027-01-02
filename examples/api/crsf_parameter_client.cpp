#include <crsf/crsf.hpp>

#include <chrono>
#include <iostream>
#include <thread>

int
main(int argc, char **argv)
{
    // Without an argument, search for a serial port with a CRSF device
    crsf::Result<crsf::Connection> connection = crsf::Connection::open(argc > 1 ? argv[1] : "");
    if (!connection) { return 1; }

    // Read all parameters of the transmitter
    constexpr crsf::Address address = crsf::Address::Transmitter;
    crsf::ParameterClient client(*connection);
    const crsf::Result<std::vector<crsf::message::DeviceInfo>> devices = client.discover(address);
    if (!devices || devices->empty()) { return 1; }
    const crsf::Result<crsf::ParameterTree> tree = client.read_all(devices->front());
    if (!tree) { return 1; }

    // Find the telemetry ratio and keep its original value
    const std::optional<std::uint8_t> number = tree->find("Telem Ratio");
    if (!number) { return 1; }
    const crsf::parameter::TextSelection original =
        std::get<crsf::parameter::TextSelection>(tree->parameters.at(*number).value);
    std::cout << "Original: " << original.selected() << std::endl;

    // Change the telemetry ratio for a few seconds
    crsf::parameter::TextSelection changed = original;
    if (!changed.select("1:64")) { return 1; }
    const crsf::Result<void> written = client.write(address, *number, changed);

    // Read only this parameter again
    const crsf::Result<crsf::Parameter> current = client.read(address, *number);
    if (current)
    {
        std::cout << "Changed: "
                  << std::get<crsf::parameter::TextSelection>(current->value).selected()
                  << std::endl;
    }
    std::this_thread::sleep_for(std::chrono::seconds(5));

    // Restore the original value, even if the change was not confirmed
    if (!client.write(address, *number, original)) { return 1; }
    std::cout << "Restored: " << original.selected() << std::endl;
    if (!written || !current) { return 1; }

    // Run the command that enables the WiFi of the receiver. This ends the radio link, so the
    // transmitter cannot report the end of the command and a timeout is expected.
    const std::optional<std::uint8_t> wifi = tree->find("WiFi Connectivity/Enable Rx WiFi");
    if (!wifi) { return 1; }
    const crsf::Result<crsf::parameter::Command> executed =
        client.execute(address, *wifi, {}, std::chrono::seconds(5));
    if (!executed && executed.error() != crsf::Errc::timeout) { return 1; }
    std::cout << "Requested the WiFi of the receiver" << std::endl;
}
