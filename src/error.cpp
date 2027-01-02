#include "crsf/error.hpp"

#include <string>

namespace crsf
{
namespace
{

struct Category final : std::error_category
{
    const char *
    name() const noexcept override
    {
        return "crsf";
    }

    std::string
    message(int value) const override
    {
        switch (static_cast<Errc>(value))
        {
        case Errc::timeout:
            return "timed out waiting for data";
        case Errc::payload_too_large:
            return "payload does not fit into a CRSF frame";
        case Errc::invalid_value:
            return "invalid value or parameter type";
        case Errc::malformed_payload:
            return "malformed payload";
        case Errc::command_crc_mismatch:
            return "direct command CRC mismatch";
        case Errc::value_rejected:
            return "device did not accept the parameter value";
        case Errc::out_of_range:
            return "parameter number out of range";
        case Errc::no_device:
            return "no CRSF device found on any serial port";
        case Errc::cancelled:
            return "command was cancelled";
        }
        return "unknown CRSF error";
    }
};

} // namespace

const std::error_category &
error_category() noexcept
{
    static const Category category;
    return category;
}

} // namespace crsf
