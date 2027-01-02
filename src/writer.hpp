#pragma once

#include "codec_helpers.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace crsf
{

/// Writes the fields of a payload. Has the same interface as Reader, see
/// codec_helpers.hpp.
class Writer
{
public:
    static constexpr bool reading = false;

    /// Writes integers and enumerators one after another.
    ///
    /// @param values  values to write
    template <Scalar... T>
    void
    operator()(const T &...values)
    {
        (put(static_cast<std::uint64_t>(values), sizeof(T)), ...);
    }

    /// Writes a fixed discriminator byte.
    ///
    /// @param value  value of the byte
    void
    tag(std::uint8_t value)
    {
        put(value, 1);
    }

    /// Writes an unsigned integer with 24 bits.
    ///
    /// @param v  value to write; larger values are an error
    void
    u24(const std::uint32_t &v)
    {
        check(v <= 0xFFFFFF);
        put(v, 3);
    }

    /// Writes a signed integer with 24 bits.
    ///
    /// @param v  value to write; values out of range are an error
    void
    i24(const std::int32_t &v)
    {
        check(v >= -0x800000 && v <= 0x7FFFFF);
        put(static_cast<std::uint64_t>(v), 3);
    }

    /// Writes an optional trailing field.
    ///
    /// @param v  value to write; must be absent if a preceding one is
    template <Scalar T>
    void
    optional(const std::optional<T> &v)
    {
        check(!(v && absent_)); // a field cannot follow an absent one
        if (v)
        {
            (*this)(*v);
        }
        else
        {
            absent_ = true;
        }
    }

    /// Writes a text with its terminator.
    ///
    /// @param s  text to write; must not contain a NUL character
    void
    string(const std::string &s)
    {
        check(s.find('\0') == std::string::npos);
        out_.insert(out_.end(), s.begin(), s.end());
        put(0, 1);
    }

    /// Writes a text like string(). Exists because the functions of Reader differ.
    ///
    /// @param s  text to write
    void
    tail_string(const std::string &s)
    {
        string(s);
    }

    /// Writes a NUL-padded field.
    ///
    /// @param s     text to write
    /// @param size  size of the field; longer texts are an error
    void
    fixed_string(const std::string &s, std::size_t size)
    {
        check(s.size() <= size && s.find('\0') == std::string::npos);
        if (!ok_)
        {
            return;
        }
        out_.insert(out_.end(), s.begin(), s.end());
        out_.resize(out_.size() + size - s.size());
    }

    /// Writes bytes without a length or terminator.
    ///
    /// @param data  bytes to write
    void
    rest(const std::vector<std::uint8_t> &data)
    {
        out_.insert(out_.end(), data.begin(), data.end());
    }

    /// Writes the elements of a list one after another.
    ///
    /// @param values   elements to write
    /// @param element  function that writes one element
    template <class T, class F>
    void
    list(const std::vector<T> &values, std::size_t, F &&element)
    {
        for (const T &value : values)
        {
            element(value);
        }
    }

    /// Reports an error if a condition is not met.
    ///
    /// @param condition  condition to check
    void
    check(bool condition)
    {
        ok_ = ok_ && condition;
    }

    /// @return whether no error occurred so far
    bool
    ok() const
    {
        return ok_;
    }

    /// @return the written bytes, which are moved out of the Writer
    std::vector<std::uint8_t>
    take()
    {
        return std::move(out_);
    }

private:
    void
    put(std::uint64_t bits, std::size_t size)
    {
        while (size-- > 0)
        {
            out_.push_back(static_cast<std::uint8_t>(bits >> (8 * size)));
        }
    }

    std::vector<std::uint8_t> out_;
    bool ok_ = true;
    bool absent_ = false;
};

} // namespace crsf
