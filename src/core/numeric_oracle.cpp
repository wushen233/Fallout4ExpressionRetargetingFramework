#include "ferf/numeric_oracle.h"
#include "ferf/packed_basis.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>

namespace ferf
{
    OwnedCommitComparison CompareOwnedCommit(
        std::span<const float> actualNative, std::span<const float> expectedMerged,
        std::span<float> scratch, const PackedDiff& owned, float weight) noexcept
    {
        OwnedCommitComparison result;
        if (!owned.modelVertices || owned.modelVertices > 65535 ||
            actualNative.empty() || actualNative.size() != expectedMerged.size() ||
            actualNative.size() != scratch.size() || actualNative.size() != std::size_t(owned.modelVertices) * 3 ||
            !std::isfinite(weight) || weight <= 0.0F || weight > 1.0F) {
            result.status = OwnedCommitStatus::InvalidDomain;
            return result;
        }
        const auto overlaps = [](std::span<const float> a, std::span<const float> b) {
            const std::less<const float*> less;
            return less(a.data(), b.data() + b.size()) && less(b.data(), a.data() + a.size());
        };
        if (overlaps(actualNative,scratch) || overlaps(expectedMerged,scratch) ||
            overlaps(actualNative,expectedMerged) ||
            !std::all_of(actualNative.begin(),actualNative.end(),[](float v){ return std::isfinite(v); }) ||
            !std::all_of(expectedMerged.begin(),expectedMerged.end(),[](float v){ return std::isfinite(v); })) {
            result.status = OwnedCommitStatus::InvalidDomain;
            return result;
        }
        std::copy(actualNative.begin(), actualNative.end(), scratch.begin());
        if (!ApplyOgDiff(scratch, owned.bytes, owned.modelVertices, owned.packedVertices,
                         owned.runCount, owned.scale, weight)) {
            result.status = OwnedCommitStatus::ArithmeticFailed;
            return result;
        }
        bool floatMatch = true, packedMatch = true;
        for (std::size_t i = 0; i < scratch.size(); ++i) {
            const auto late = std::bit_cast<std::uint32_t>(scratch[i]);
            const auto early = std::bit_cast<std::uint32_t>(expectedMerged[i]);
            floatMatch &= late == early;
            result.changedFloat += late != std::bit_cast<std::uint32_t>(actualNative[i]);
            const auto packedLate = PackOgBasis(scratch[i]);
            packedMatch &= packedLate == PackOgBasis(expectedMerged[i]);
            result.changedPacked += packedLate != PackOgBasis(actualNative[i]);
        }
        result.status = !floatMatch ? OwnedCommitStatus::FloatMismatch :
            !packedMatch ? OwnedCommitStatus::PackedMismatch : OwnedCommitStatus::Exact;
        return result;
    }

    bool ApplyOgDiff(std::span<float> xyz, std::span<const std::uint8_t> payload,
        std::uint32_t modelVertices, std::uint32_t packedVertices, std::uint32_t runs,
        float scale, float weight) noexcept
    {
        if (!modelVertices || modelVertices > 65535 || packedVertices > modelVertices ||
            runs > modelVertices / 4 || xyz.size() != static_cast<std::size_t>(modelVertices) * 3 ||
            payload.size() != static_cast<std::size_t>(packedVertices) * 6 + runs ||
            !std::isfinite(scale) || !std::isfinite(weight) || weight < 0 || weight > 1) { return false; }
        const auto data = payload.first(static_cast<std::size_t>(packedVertices) * 6);
        const auto runBytes = payload.subspan(data.size());
        std::size_t covered = 0, kept = 0;
        for (auto byte : runBytes) {
            const auto run = std::bit_cast<std::int8_t>(byte);
            if (!run || run == -128) { return false; }
            const auto length = static_cast<std::size_t>(run < 0 ? -run : run) * 4;
            covered += length;
            if (run > 0) { kept += length; }
            if (covered > modelVertices || kept > packedVertices) { return false; }
        }
        // Native handles an uncompressed suffix after the run stream; require
        // complete group coverage (or no runs and fully packed).
        const auto suffix = static_cast<std::size_t>(modelVertices) - covered;
        if ((runs && suffix >= 4) || kept + suffix != packedVertices) { return false; }
        const volatile float scaled = scale * weight;
        if (!std::isfinite(static_cast<float>(scaled))) { return false; }
        std::size_t vertex = 0, offset = 0;
        const auto apply = [&](std::size_t vertices) {
            for (std::size_t i = 0; i < vertices * 3; ++i) {
                const auto bits = static_cast<std::uint16_t>(data[offset] |
                    (static_cast<std::uint16_t>(data[offset + 1]) << 8));
                offset += 2;
                const volatile float delta = static_cast<float>(std::bit_cast<std::int16_t>(bits)) * scaled;
                const volatile float sum = xyz[vertex * 3 + i] + delta;
                if (!std::isfinite(static_cast<float>(sum))) { return false; }
                xyz[vertex * 3 + i] = sum;
            }
            vertex += vertices;
            return true;
        };
        for (auto byte : runBytes) {
            const auto run = std::bit_cast<std::int8_t>(byte);
            if (run < 0) { vertex += static_cast<std::size_t>(-run) * 4; }
            else if (!apply(static_cast<std::size_t>(run) * 4)) { return false; }
        }
        return apply(suffix) && vertex == modelVertices && offset == data.size();
    }
}
