#pragma once

#include "codec_helpers.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace crsf
{

/// Reads the fields of a payload. Has the same interface as Writer, see
/// codec_helpers.hpp.
class Reader
{
public:
    static constexpr bool reading = true;

    /// @param data  bytes to read; must outlive the Reader
    explicit Reader(std::span<const std::uint8_t> data) : data_(data) {}

    /// Reads integers and enumerators one after another.
    ///
    /// @param values  where to store the values
    template <Scalar... T>
    void
    operator()(T &...values)
    {
        (get(values), ...);
    }

    /// Reads a fixed discriminator byte. Another value makes the data unsupported().
    ///
    /// @param expected  value of the byte
    void
    tag(std::uint8_t expected)
    {
        if (static_cast<std::uint8_t>(bits(1)) != expected)
        {
            unsupported_ = true;
        }
    }

    /// Reads an unsigned integer with 24 bits.
    ///
    /// @param v  where to store the value
    void
    u24(std::uint32_t &v)
    {
        v = static_cast<std::uint32_t>(bits(3));
    }

    /// Reads a signed integer with 24 bits.
    ///
    /// @param v  where to store the value
    void
    i24(std::int32_t &v)
    {
        v = static_cast<std::int32_t>(bits(3));
        if (v & 0x800000)
        {
            v -= 0x1000000;
        }
    }

    /// Reads an optional trailing field.
    ///
    /// @param v  where to store the value; empty if no data is left
    template <Scalar T>
    void
    optional(std::optional<T> &v)
    {
        v.reset();
        if (remaining() >= sizeof(T))
        {
            get(v.emplace());
        }
    }

    /// Reads a text. The terminator may be missing at the end of the payload.
    ///
    /// @param s  where to store the text; no remaining data is an error
    void
    string(std::string &s)
    {
        check(remaining() > 0);
        tail_string(s);
    }

    /// Reads a text like string(), but the text may be missing.
    ///
    /// @param s  where to store the text; empty if no data is left
    void
    tail_string(std::string &s)
    {
        s.clear();
        while (remaining() > 0)
        {
            const char c = static_cast<char>(bits(1));
            if (c == '\0')
            {
                break;
            }
            s.push_back(c);
        }
    }

    /// Reads a NUL-padded field.
    ///
    /// @param s     where to store the text without the padding
    /// @param size  size of the field
    void
    fixed_string(std::string &s, std::size_t size)
    {
        check(remaining() >= size);
        if (!ok_)
        {
            return;
        }
        s.assign(data_.begin(), data_.begin() + static_cast<std::ptrdiff_t>(size));
        s.resize(std::min(s.find('\0'), s.size()));
        data_ = data_.subspan(size);
    }

    /// Reads all remaining bytes.
    ///
    /// @param data  where to store the bytes
    void
    rest(std::vector<std::uint8_t> &data)
    {
        data.assign(data_.begin(), data_.end());
        data_ = {};
    }

    /// Reads elements until the end of the payload.
    ///
    /// @param values        where to store the elements
    /// @param element_size  number of bytes of one element
    /// @param element       function that reads one element
    template <class T, class F>
    void
    list(std::vector<T> &values, std::size_t element_size, F &&element)
    {
        values.clear();
        while (ok_ && remaining() >= element_size)
        {
            element(values.emplace_back());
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

    /// @return the number of bytes that were not read yet
    std::size_t
    remaining() const
    {
        return data_.size();
    }

    /// @return whether a discriminator byte did not match the expected layout
    bool
    unsupported() const
    {
        return unsupported_;
    }

private:
    std::uint64_t
    bits(std::size_t size)
    {
        check(remaining() >= size);
        if (!ok_)
        {
            return 0;
        }
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < size; ++i)
        {
            value = value << 8 | data_[i];
        }
        data_ = data_.subspan(size);
        return value;
    }

    template <class T>
    void
    get(T &value)
    {
        if constexpr (std::same_as<T, bool>)
        {
            value = bits(1) != 0;
        }
        else
        {
            value = static_cast<T>(bits(sizeof(T)));
        }
    }

    std::span<const std::uint8_t> data_;
    bool ok_ = true;
    bool unsupported_ = false;
};

} // namespace crsf
