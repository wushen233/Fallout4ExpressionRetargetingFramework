#pragma once

#include <bit>
#include <cstdint>

namespace ferf
{
    // OG writer at 1BC40C0. The subnormal shift has x86's masked CL semantics.
    [[nodiscard]] constexpr std::uint16_t PackOgBasis(float source) noexcept
    {
        const auto bits = std::bit_cast<std::uint32_t>(source);
        const auto sign = (bits >> 16) & 0x8000u;
        auto magnitude = bits & 0x7FFFFFFFu;
        if (magnitude > 0x47FFEFFFu) {
            return static_cast<std::uint16_t>(sign | 0x7FFFu);
        }
        if (magnitude < 0x38800000u) {
            const auto shift = (0x71u - (magnitude >> 23)) & 31u;
            magnitude = ((magnitude & 0x7FFFFFu) | 0x800000u) >> shift;
        } else {
            magnitude += 0xC8000000u;
        }
        const auto rounded = (magnitude + 0xFFFu + ((magnitude >> 13) & 1u)) >> 13;
        return static_cast<std::uint16_t>(sign | (rounded & 0x7FFFu));
    }
}
