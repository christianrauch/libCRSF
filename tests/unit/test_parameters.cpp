#include "parameters.hpp"

#include <gtest/gtest.h>

#include <chrono>

using namespace crsf;

/// Decodes a parameter named "Name" in folder 3 and encodes it again.
///
/// @tparam T       expected type of the parameter
/// @param type     transmitted type
/// @param content  bytes after the name
template <class T>
static T
decode(std::uint8_t type, const std::vector<std::uint8_t> &content)
{
    std::vector<std::uint8_t> data{3, type, 'N', 'a', 'm', 'e', 0};
    data.insert(data.end(), content.begin(), content.end());
    const Parameter parameter = decode_parameter(data).value();
    EXPECT_EQ(parameter.parent, 3);
    EXPECT_EQ(parameter.name, "Name");
    EXPECT_FALSE(parameter.hidden);
    EXPECT_EQ(encode_parameter(parameter), data);
    return std::get<T>(parameter.value);
}

/// @param p          decoded parameter
/// @param value      expected value
/// @param min        expected minimum
/// @param max        expected maximum
/// @param initial    expected default value
template <class T>
static void
expect_integer(const T &p, std::int64_t value, std::int64_t min, std::int64_t max,
               std::int64_t initial)
{
    EXPECT_EQ(p.value, value);
    EXPECT_EQ(p.min, min);
    EXPECT_EQ(p.max, max);
    EXPECT_EQ(p.default_value, initial);
    EXPECT_EQ(p.unit, "mW");
}

TEST(Parameters, Integers)
{
    using namespace crsf::parameter;
    expect_integer(decode<Uint8>(0x00, {200, 1, 250, 12, 'm', 'W', 0}), 200, 1, 250, 12);
    expect_integer(decode<Int8>(0x01, {0xFF, 0x80, 100, 12, 'm', 'W', 0}), -1, -128, 100, 12);
    expect_integer(decode<Uint16>(0x02, {0xFF, 0xFE, 0, 1, 0xFF, 0xFF, 1, 0, 'm', 'W', 0}), 65534,
                   1, 65535, 256);
    expect_integer(decode<Int16>(0x03, {0xFF, 0xFE, 0x80, 0, 1, 0, 0, 2, 'm', 'W', 0}), -2, -32768,
                   256, 2);
    expect_integer(decode<Uint32>(0x04,
                                  {
                                      0xFF, 0xFF, 0xFF, 0xFE, 0, 0, 0,   1,   0xFF, 0xFF,
                                      0xFF, 0xFF, 0,    1,    0, 0, 'm', 'W', 0,
                                  }),
                   4294967294, 1, 4294967295, 65536);
    expect_integer(decode<Int32>(0x05,
                                 {
                                     0xFF, 0xFF, 0xFF, 0xFE, 0x80, 0, 0,   0,   0, 1,
                                     0,    0,    0,    0,    0,    2, 'm', 'W', 0,
                                 }),
                   -2, -2147483648, 65536, 2);
}

TEST(Parameters, TextSelection)
{
    const parameter::TextSelection selection = decode<parameter::TextSelection>(
        0x09, {'O', 'f', 'f', ';', 'O', 'n', 0, 1, 0, 2, 3, 'm', 'W', 0});
    EXPECT_EQ(selection.options, "Off;On");
    expect_integer(selection, 1, 0, 2, 3);
}

TEST(Parameters, String)
{
    const parameter::String string = decode<parameter::String>(0x0A, {'a', 'b', 0, 16});
    EXPECT_EQ(string.value, "ab");
    EXPECT_EQ(string.max_length, 16);
}

TEST(Parameters, Folder)
{
    EXPECT_EQ(decode<parameter::Folder>(0x0B, {1, 2, 200, 0xFF}).children,
              (std::vector<std::uint8_t>{1, 2, 200}));
}

TEST(Parameters, Info) { EXPECT_EQ(decode<parameter::Info>(0x0C, {'v', '1', 0}).info, "v1"); }

TEST(Parameters, Command)
{
    const parameter::Command command = decode<parameter::Command>(0x0D, {2, 255, 'O', 'K', 0});
    EXPECT_EQ(command.status, parameter::CommandStatus::Progress);
    EXPECT_EQ(command.timeout, std::chrono::milliseconds(25500));
    EXPECT_EQ(command.info, "OK");
}

TEST(Parameters, Unknown)
{
    const parameter::Unknown unknown = decode<parameter::Unknown>(0x20, {1, 2, 3});
    EXPECT_EQ(unknown.type, 0x20);
    EXPECT_EQ(unknown.data, (std::vector<std::uint8_t>{1, 2, 3}));
}

TEST(Parameters, Truncated)
{
    EXPECT_EQ(decode_parameter({}).error(), Errc::malformed_payload);
    EXPECT_EQ(decode_parameter(std::vector<std::uint8_t>{0, 0x00, 'N', 0, 1, 2}).error(),
              Errc::malformed_payload);
}

TEST(Parameters, FloatLayout)
{
    const std::vector<std::uint8_t> data{
        0, 0x88, 'f', 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 9, 0, 0, 0, 1, 1, 0, 0, 0, 2, 'V', 0,
    };
    const Parameter parameter = decode_parameter(data).value();
    EXPECT_TRUE(parameter.hidden);
    const parameter::Float &value = std::get<parameter::Float>(parameter.value);
    EXPECT_EQ(value.value, 0.5);
    EXPECT_EQ(value.min, 0);
    EXPECT_EQ(value.max, 0.9);
    EXPECT_EQ(value.default_value, 0.1);
    EXPECT_EQ(value.decimal_point, 1);
    EXPECT_EQ(value.step_size, 0.2);
    EXPECT_EQ(value.unit, "V");
    EXPECT_EQ(encode_parameter(parameter), data);
}

TEST(Parameters, OutOfRangeWithoutName)
{
    EXPECT_TRUE(std::holds_alternative<parameter::OutOfRange>(
        decode_parameter(std::vector<std::uint8_t>{0, 127}).value().value));
}

TEST(Parameters, Values)
{
    EXPECT_EQ(encode_value(parameter::Float{{}, 2.58, 0, 0, 0, 2, 0, ""}),
              (std::vector<std::uint8_t>{0, 0, 1, 2}));
    EXPECT_EQ(encode_value(parameter::TextSelection{{}, "a;b", 1, 0, 1, 0, ""}),
              std::vector<std::uint8_t>{1});
    EXPECT_EQ(encode_value(parameter::String{{}, "ab", 5}),
              (std::vector<std::uint8_t>{'a', 'b', 0}));
    EXPECT_EQ(encode_value(parameter::Command{{}, parameter::CommandStatus::Poll, {}, ""}),
              std::vector<std::uint8_t>{6});
    EXPECT_EQ(encode_value(parameter::Info{{}, "x"}).error(), Errc::invalid_value);
}

TEST(Parameters, WrittenValues)
{
    const ParameterValue number = parameter::Float{{}, 0, 0, 5, 0, 2, 0, "V"};
    const ParameterValue changed =
        decode_value(number, std::vector<std::uint8_t>{0, 0, 1, 2}).value();
    EXPECT_EQ(std::get<parameter::Float>(changed).value, 2.58);
    EXPECT_EQ(std::get<parameter::Float>(changed).max, 5);
    EXPECT_EQ(decode_value(number, std::vector<std::uint8_t>{1}).error(), Errc::malformed_payload);
    EXPECT_EQ(decode_value(parameter::Info{}, {}).error(), Errc::invalid_value);
}

TEST(Parameters, NotRepresentable)
{
    EXPECT_EQ(encode_parameter({0, false, "a", parameter::Folder{{}, {0xFF}}}).error(),
              Errc::invalid_value);
    EXPECT_EQ(
        encode_parameter({0, false, "a", parameter::Command{{}, {}, std::chrono::seconds(26), ""}})
            .error(),
        Errc::invalid_value);
}
