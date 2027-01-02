# libCRSF

Library for the [CRSF protocol](https://github.com/tbs-fpv/tbs-crsf-spec), which connects radio
control receivers, transmitters and flight controllers over a serial port. It is primarily meant
for [ExpressLRS](https://www.expresslrs.org) and runs on Linux, macOS and Windows.

- **Messages:** send and receive every message type of the specification, such as RC channels,
  link statistics and telemetry
- **Commands:** send and receive direct commands, such as entering binding mode
- **Parameters:** list, read and change the settings of receivers and transmitters, or offer
  settings as a device
- **ExpressLRS:** additional messages that are not part of the specification, such as the binding
  ID and the status of the transmitter
- **Serial port:** finds the port of a receiver automatically and supports its unusual baud rate

## Build

Dependencies:

- CMake 4.2 or newer
- C++23
- [Asio](https://think-async.com/Asio/) 1.20 or newer
- glibc 2.42 or newer, only on Linux

On Ubuntu 26.04, build the library and show the messages of a connected receiver with:

```sh
sudo apt install g++ cmake pkgconf libasio-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/crsf_messages_read /dev/ttyUSB0
```

`crsf_messages_read` shows RC channels, link statistics and the status of the transmitter until it
is stopped with Ctrl-C. `crsf_parameters_list` lists all parameters of the receiver and the
transmitter. Both change nothing on the devices. Access to the port usually requires membership in
the `dialout` group.

On Windows, install Asio with `vcpkg install asio` and add
`-DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake` to the first `cmake` command.

## Usage

### CMake

Install the library with `sudo cmake --install build`, on Linux followed by `sudo ldconfig`. Then
link it in another project:

```cmake
find_package(libCRSF REQUIRED)
target_link_libraries(my_program PRIVATE crsf::crsf)
```

### Concepts

- **Connection:** everything is sent and received over a serial port, which connects the program to
  a receiver or another device.
- **Messages** are the basis of the communication. Each one is sent as a frame with a type and
  values, such as the RC channels or a position. Some are sent to all devices, others have a route
  with the addresses of destination and origin.
- **Commands** let a device do something, such as entering binding mode. They are sent inside of a
  message, and the device can acknowledge them with another one.
- **Parameters** are the settings of a device, such as the telemetry ratio. They are read and
  changed with several messages: a request for each parameter and the responses of the device. Each
  parameter has a number, which depends on the device, and a name.

### API overview

A single header contains the whole library:

```cpp
#include <crsf/crsf.hpp>
```

The following lines only show the function calls. Those that can fail return a `Result`, see
[Error checking](#error-checking).

Open a connection:

```cpp
crsf::Result<crsf::Connection> connection = crsf::Connection::open("/dev/ttyUSB0");
```

Send and receive messages, which are in the namespace `crsf::message`:

```cpp
connection->send(crsf::message::Gps{.latitude = 51.4779, .longitude = 0});

// Wait for a certain message, or for any message
crsf::Result<crsf::message::RcChannels> rc = connection->receive<crsf::message::RcChannels>();
crsf::Result<crsf::Message> message = connection->receive();
```

Send a command, which is in the namespace `crsf::command`:

```cpp
crsf::message::Command command;
command.route = {
    .destination = crsf::Address::Receiver,
    .origin = crsf::Address::FlightController,
};
command.command = crsf::command::ReceiverBind{};
connection->send(command);
```

Create a parameter client:

```cpp
crsf::ParameterClient client(*connection);
```

Read and write the parameter with the number 3, whose type is in the namespace `crsf::parameter`:

```cpp
crsf::Result<crsf::Parameter> parameter = client.read(crsf::Address::Transmitter, 3);

crsf::parameter::TextSelection value = std::get<crsf::parameter::TextSelection>(parameter->value);
value.select("1:64");
client.write(crsf::Address::Transmitter, 3, value);
```

### Error checking

Functions that can fail return a `Result<T>`, which is a `std::expected<T, std::error_code>`. It
contains either the value or the error. There are two ways to check it.

With conditions:

```cpp
const crsf::Result<crsf::message::RcChannels> rc =
    connection->receive<crsf::message::RcChannels>(std::chrono::seconds(1));
if (rc)
{
    std::cout << rc->channels[0] << std::endl; // access the value with * or ->
}
else if (rc.error() == crsf::Errc::timeout)
{
    std::cerr << "No channels received" << std::endl; // handle a certain error
}
else
{
    std::cerr << rc.error().message() << std::endl; // text of any error
}
```

With exceptions, since `value()` returns the value or throws an exception with the error:

```cpp
try
{
    crsf::Connection connection = crsf::Connection::open("/dev/ttyUSB0").value();
    connection.send(crsf::message::Gps{.latitude = 51.4779, .longitude = 0}).value();
    const crsf::message::RcChannels rc = connection.receive<crsf::message::RcChannels>().value();
}
catch (const std::bad_expected_access<std::error_code> &exception)
{
    std::cerr << exception.error().message() << std::endl;
}
```

- Functions without a value, such as `Connection::send()`, return a `Result<void>`, which only tells
  whether they succeeded: `if (!connection->send(message)) { ... }`.
- `Errc` contains the errors of the library, such as `Errc::timeout`. Errors of the serial port are
  those of the operating system, for example if the port does not exist.

### Examples

These programs in `examples/api` each show one part of the library. They take the serial port as an
argument, or search for a receiver without one. If something fails, they end with the exit code 1.
Except for `crsf_command_receive` and `crsf_parameter_server`, which act as a receiver, they run with
a real ExpressLRS receiver that is connected to its transmitter.

#### Send a message

`crsf_message_send` sends a position, which the receiver forwards to the remote control:

```cpp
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
```

#### Receive messages

`crsf_message_receive` prints the first 8 RC channels and the quality of the radio link once:

```cpp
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
```

#### Send commands

`crsf_command_send` lets the receiver enter binding mode and, after 5 s, restart into the
bootloader. This **ends the radio link** until the receiver is power cycled. The existing binding
is kept, unless another transmitter binds the receiver in the meantime.

```cpp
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
```

#### Receive a command

`crsf_command_receive` acts as a receiver and acknowledges the bind command. It gives up if no
command arrives within 2 s:

```cpp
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
```

On Linux, `socat` can connect it to `crsf_command_send` without any hardware:

```sh
socat pty,raw,echo=0,link=/tmp/receiver pty,raw,echo=0,link=/tmp/controller &
./build/crsf_command_receive /tmp/receiver &
./build/crsf_command_send /tmp/controller
```

#### Read and change parameters

`crsf_parameter_client` sets the telemetry ratio of the transmitter to 1:64 and restores the
original value after 5 s. If the program is interrupted in between, the **changed value remains**.
It then enables the WiFi of the receiver, which **ends the radio link** until the receiver is power
cycled.

```cpp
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
```

#### Offer parameters

`crsf_parameter_server` acts as a receiver with one parameter, which `crsf_parameters_list` can show:

```cpp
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
```

#### Send an MSP request

`crsf_msp_request` asks the receiver and the transmitter for their binding IDs. MSP is the protocol
of flight controllers such as Betaflight, whose messages are sent inside of CRSF messages:

```cpp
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
```

## ExpressLRS

The library is primarily meant for ExpressLRS transmitters and receivers. These
properties of ExpressLRS 4.x are not obvious from the messages:

- **Baud rate:** 420000, which is the default of `Connection::open()`.
- **Channels:** unless the packet rate has "Full" in its name, channel 5 has only
  two positions (armed or not) and channels 6 to 12 have a reduced resolution.
  Channel 13 is not transmitted, 14 is a copy of 5, 15 is the link quality and
  16 the RSSI.
- **Channels that are not transmitted** have the value
  `message::RcChannels::expresslrs_no_value`, which looks like a switch that is fully on.
- **Command parameters:** `parameter::Command::timeout` is ten times too long, because
  ExpressLRS sends it in units of 10 ms instead of 100 ms.
- **Commands:** receivers know commands that are not part of the specification, which
  enter binding mode, restart into the bootloader or set the model ID: `message::elrs::Bind`,
  `message::elrs::Bootloader` and `message::elrs::SetModelId`. Transmitters do not support them.
- **Status:** transmitters report warnings such as "Model Mismatch" on request with
  `message::elrs::StatusRequest`, see the example `crsf_messages_read`.
- **Binding ID:** transmitters and receivers answer `message::elrs::BindingIdRequest`, an MSP
  message, see the example `crsf_msp_request`. It is calculated from the bind phrase, which cannot
  be read.
- **Link statistics:** `rf_profile` is the packet rate, see
  `message::LinkStatistics::expresslrs_packet_rate()`. Receivers do not know the
  downlink and report it as 0.
