#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace ferf
{
    struct PackedDiff
    {
        std::uint32_t modelVertices = 0;
        std::uint32_t packedVertices = 0;
        std::uint32_t runCount = 0;
        float scale = 0;
        std::vector<std::uint8_t> bytes;

        [[nodiscard]] bool Matches(
            std::uint32_t observedModelVertices, std::uint32_t observedPackedVertices,
            std::uint32_t observedRuns, float observedScale,
            std::span<const std::uint8_t> observed) const noexcept;
    };

    [[nodiscard]] std::optional<PackedDiff> CompactPrimaryDiff(
        std::span<const std::uint8_t> delta, std::uint32_t modelVertices, float scale);
}
