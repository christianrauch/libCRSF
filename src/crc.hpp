#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace crsf
{

/// MSB-first CRC-8 with zero initial value, as used by CRSF.
///
/// @tparam Polynomial  generator polynomial without its highest bit
/// @param data         bytes to check
/// @param crc          CRC of the preceding bytes, to continue a calculation
/// @return the CRC of all bytes
template <std::uint8_t Polynomial>
constexpr std::uint8_t
crc8(std::span<const std::uint8_t> data, std::uint8_t crc = 0)
{
    constexpr std::array<std::uint8_t, 256> table = []
    {
        std::array<std::uint8_t, 256> t{};
        for (unsigned i = 0; i < 256; ++i)
        {
            unsigned c = i;
            for (int bit = 0; bit < 8; ++bit)
            {
                c = (c & 0x80U) ? (c << 1U) ^ Polynomial : c << 1U;
            }
            t[i] = static_cast<std::uint8_t>(c);
        }
        return t;
    }();
    for (const std::uint8_t byte : data)
    {
        crc = table[crc ^ byte];
    }
    return crc;
}

} // namespace crsf
