#include "ferf/packed_diff.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ferf
{
    bool PackedDiff::Matches(
        std::uint32_t observedModelVertices, std::uint32_t observedPackedVertices,
        std::uint32_t observedRuns, float observedScale,
        std::span<const std::uint8_t> observed) const noexcept
    {
        return observedModelVertices == modelVertices && observedPackedVertices == packedVertices &&
            observedRuns == runCount && std::isfinite(observedScale) && observedScale == scale &&
            std::ranges::equal(observed, bytes);
    }

    std::optional<PackedDiff> CompactPrimaryDiff(
        std::span<const std::uint8_t> delta, std::uint32_t modelVertices, float scale)
    {
        constexpr std::size_t bytesPerVertex = 6;
        constexpr std::size_t groupBytes = 4 * bytesPerVertex;
        if (!modelVertices || modelVertices > UINT16_MAX || !std::isfinite(scale) ||
            delta.size() != modelVertices * bytesPerVertex) {
            return std::nullopt;
        }

        PackedDiff result;
        result.modelVertices = modelVertices;
        result.scale = scale;
        result.bytes.reserve(delta.size() + modelVertices / 4);
        std::vector<std::uint8_t> runs;
        int run = 0;
        while (delta.size() >= groupBytes) {
            const auto group = delta.first(groupBytes);
            bool keep = false;
            for (std::size_t offset = 0; offset < group.size(); offset += 2) {
                std::int16_t component = 0;
                std::memcpy(&component, group.data() + offset, sizeof(component));
                const auto scaled = static_cast<float>(component) * scale;
                if (!std::isfinite(scaled)) {
                    return std::nullopt;
                }
                keep |= std::abs(scaled) >= 0.01F;
            }
            const auto direction = keep ? 1 : -1;
            if (run && ((run > 0) != keep || std::abs(run) == 127)) {
                runs.push_back(static_cast<std::uint8_t>(run));
                run = 0;
            }
            run += direction;
            if (keep) {
                result.bytes.insert(result.bytes.end(), group.begin(), group.end());
                result.packedVertices += 4;
            }
            delta = delta.subspan(groupBytes);
        }
        if (run) {
            runs.push_back(static_cast<std::uint8_t>(run));
        }
        result.bytes.insert(result.bytes.end(), delta.begin(), delta.end());
        result.packedVertices += static_cast<std::uint32_t>(delta.size() / bytesPerVertex);
        result.runCount = static_cast<std::uint32_t>(runs.size());
        result.bytes.insert(result.bytes.end(), runs.begin(), runs.end());
        return result;
    }
}
