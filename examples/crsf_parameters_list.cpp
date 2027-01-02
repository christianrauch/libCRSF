// Lists the parameters of all CRSF devices that can be reached through a serial
// port. Nothing is changed on the devices.
#include "common.hpp"

#include <algorithm>
#include <chrono>
#include <concepts>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <vector>

using namespace crsf;
using namespace std::chrono_literals;

/// Replaces characters that a terminal cannot show. ExpressLRS uses two characters
/// of the EdgeTX font that are not valid UTF-8.
///
/// @param text  text sent by a device
/// @return the text with arrows and question marks instead
std::string
printable(std::string_view text)
{
    std::string result;
    for (const char c : text)
    {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte == 0xC0)
        {
            result += "\xE2\x86\x91"; // up arrow
        }
        else if (byte == 0xC1)
        {
            result += "\xE2\x86\x93"; // down arrow
        }
        else
        {
            result += byte >= 0x20 && byte < 0x7F ? c : '?';
        }
    }
    return result;
}

/// Separates optional text from what precedes it.
///
/// @param text  optional text
/// @return the text with a leading space, or nothing if it is empty
std::string
spaced(std::string_view text)
{
    return text.empty() ? "" : std::format(" {}", text);
}

/// Describes a selection. Devices may report a value for which they do not provide
/// an option.
///
/// @param p  parameter to describe
/// @return the selected option and all options
std::string
describe_selection(const parameter::TextSelection &p)
{
    if (p.value >= p.option_list().size())
    {
        return std::format("invalid value {}, expected {} to {} (options: {})", p.value, p.min,
                           p.max, p.options);
    }
    return std::format("{}{} (options: {})", p.selected(), spaced(p.unit), p.options);
}

std::string
describe(const ParameterValue &value)
{
    return std::visit(
        []<class T>(const T &p) -> std::string
        {
            if constexpr (std::same_as<T, parameter::TextSelection>)
            {
                return describe_selection(p);
            }
            else if constexpr (std::same_as<T, parameter::String>)
            {
                return std::format("\"{}\"", p.value);
            }
            else if constexpr (std::same_as<T, parameter::Info>)
            {
                return p.info;
            }
            else if constexpr (std::same_as<T, parameter::Folder>)
            {
                return ""; // shown by its content
            }
            else if constexpr (std::same_as<T, parameter::Command>)
            {
                return std::format("<command>{}", spaced(p.info));
            }
            else if constexpr (std::same_as<T, parameter::Unknown>)
            {
                return std::format("<unknown type {}>", p.type);
            }
            else if constexpr (std::same_as<T, parameter::OutOfRange>)
            {
                return "<out of range>";
            }
            else
            {
                return std::format("{}{} [{} to {}]", p.value, spaced(p.unit), p.min, p.max);
            }
        },
        value);
}

/// Finds the folder of a parameter that did not answer, but may still be listed.
///
/// @param tree     parameters of a device
/// @param missing  number of the parameter
/// @return the number of the folder; 0 if no other folder lists the parameter
std::uint8_t
folder_of_missing(const ParameterTree &tree, std::uint8_t missing)
{
    for (const auto &[number, parameter] : tree.parameters)
    {
        const parameter::Folder *folder = std::get_if<parameter::Folder>(&parameter.value);
        if (folder && std::ranges::contains(folder->children, missing))
        {
            return number;
        }
    }
    return 0;
}

/// Prints the content of a folder in the style of the program "tree".
///
/// @param tree    parameters of a device
/// @param folder  number of the folder
/// @param indent  text in front of each line
void
print_folder(const ParameterTree &tree, std::uint8_t folder, const std::string &indent)
{
    if (indent.size() > 64) // guards against folders that contain each other
    {
        return;
    }
    std::vector<std::uint8_t> entries;
    for (const auto &[number, parameter] : tree.parameters)
    {
        if (number != 0 && parameter.parent == folder)
        {
            entries.push_back(number);
        }
    }
    for (const std::uint8_t number : tree.missing)
    {
        if (folder_of_missing(tree, number) == folder)
        {
            entries.push_back(number);
        }
    }
    std::ranges::sort(entries);

    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const std::uint8_t number = entries[i];
        const bool last = i + 1 == entries.size();
        std::cout << indent << (last ? "└── " : "├── ") << std::format("{} ", number);
        const std::map<std::uint8_t, Parameter>::const_iterator found =
            tree.parameters.find(number);
        if (found == tree.parameters.end())
        {
            std::cout << "<no answer>" << std::endl;
            continue;
        }
        const Parameter &parameter = found->second;
        const bool is_folder = std::holds_alternative<parameter::Folder>(parameter.value);
        std::cout << printable(parameter.name);
        if (!is_folder)
        {
            std::cout << ": " << printable(describe(parameter.value));
        }
        std::cout << (parameter.hidden ? " (hidden)" : "") << std::endl;
        if (is_folder)
        {
            print_folder(tree, number, indent + (last ? "    " : "│   "));
        }
    }
}

/// Prints the parameters of all devices that answer.
///
/// @param connection  connection to the devices
/// @return whether a device answered, or the system error
Result<bool>
list_parameters(Connection &connection)
{
    ParameterClient client(connection);
    std::cout << "Searching for devices..." << std::endl;
    const Result<std::vector<message::DeviceInfo>> devices = client.discover();
    if (!devices)
    {
        return std::unexpected(devices.error());
    }
    if (devices->empty())
    {
        std::cout << "  no device answered the ping" << std::endl;
    }

    for (const message::DeviceInfo &info : *devices)
    {
        std::cout << std::format("\nDevice \"{}\" at 0x{:02X} ({}): serial 0x{:08X}, hardware "
                                 "0x{:08X}, firmware 0x{:08X}, {} parameters",
                                 printable(info.name), static_cast<unsigned>(info.route.origin),
                                 to_string(info.route.origin), info.serial_number, info.hardware_id,
                                 info.firmware_id, info.parameters_total)
                  << std::endl;
        const Result<ParameterTree> tree = client.read_all(info, 2s);
        if (!tree)
        {
            return std::unexpected(tree.error());
        }
        std::cout << std::endl << printable(info.name) << std::endl;
        print_folder(*tree, 0, "");
    }
    return !devices->empty();
}

int
main(int argc, char **argv)
{
    std::string device;
    std::uint32_t baud_rate = default_baud_rate;
    bool valid = true;
    for (int i = 1; i < argc; ++i)
    {
        const std::string_view argument = argv[i];
        if (argument == "--baud" && i + 1 < argc)
        {
            valid = valid && parse_number(argv[++i], baud_rate);
        }
        else if (!argument.starts_with("-") && device.empty())
        {
            device = argument;
        }
        else
        {
            valid = false;
        }
    }
    if (!valid)
    {
        std::cerr << "usage: crsf_parameters_list [serial device] [--baud <rate>]\n"
                     "  serial device   default: the first port with a CRSF device\n"
                     "  --baud <rate>   baud rate (default 420000, as used by ExpressLRS)"
                  << std::endl;
        return EXIT_FAILURE;
    }

    std::optional<Connection> connection = connect(device, baud_rate);
    if (!connection)
    {
        return EXIT_FAILURE;
    }
    const Result<bool> found = list_parameters(*connection);
    if (!found)
    {
        std::cerr << connection->device() << ": " << found.error().message() << std::endl;
        return EXIT_FAILURE;
    }
    return *found ? EXIT_SUCCESS : EXIT_FAILURE;
}
