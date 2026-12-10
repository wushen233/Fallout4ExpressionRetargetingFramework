#pragma once
#include <bit>
#include <cstdint>
#include <span>

namespace ferf
{
    // OG 6945C0 treats exponent 31 as finite, not IEEE half Inf/NaN.
    [[nodiscard]] constexpr float DecodeOgBasis(std::uint16_t h) noexcept
    {
        const auto sign = (static_cast<std::uint32_t>(h) & 0x8000u) << 16;
        auto exponent = static_cast<int>((h >> 10) & 31);
        auto mantissa = static_cast<std::uint32_t>(h & 1023);
        if (!exponent) {
            if (!mantissa) { return std::bit_cast<float>(sign); }
            exponent = 1;
            while (!(mantissa & 1024)) { mantissa <<= 1; --exponent; }
            mantissa &= 1023;
        }
        return std::bit_cast<float>(sign | (static_cast<std::uint32_t>(exponent + 112) << 23) |
            (mantissa << 13));
    }

    // Validates full run coverage and payload extent before touching output.
    // All buffers are FERF-owned, never engine memory.
    [[nodiscard]] bool ApplyOgDiff(std::span<float> xyz, std::span<const std::uint8_t> payload,
        std::uint32_t modelVertices, std::uint32_t packedVertices, std::uint32_t runs,
        float scale, float weight) noexcept;
}
