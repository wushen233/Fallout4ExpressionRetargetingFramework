#include "ferf/topology.h"
#include <algorithm>
#include <array>

namespace ferf
{
    namespace
    {
        std::uint64_t Key(std::array<std::uint32_t, 3> t, bool oriented) noexcept
        {
            if (oriented) {
                const std::array<std::uint32_t, 3> b{t[1], t[2], t[0]}, c{t[2], t[0], t[1]};
                t = std::min(t, std::min(b, c));
            } else {
                std::sort(t.begin(), t.end());
            }
            return (static_cast<std::uint64_t>(t[0]) << 42) |
                (static_cast<std::uint64_t>(t[1]) << 21) | t[2];
        }
    }

    TopologyResult CompareTopology(std::span<const std::uint32_t> expected,
        std::span<const std::uint8_t> actual, std::uint32_t width,
        std::uint32_t vertices, std::span<std::uint64_t> expectedScratch,
        std::span<std::uint64_t> actualScratch) noexcept
    {
        TopologyResult result;
        if (!vertices || vertices > (1u << 21) || expected.empty() ||
            expected.size() % 3 || expected.size() > std::numeric_limits<std::uint32_t>::max() ||
            (width != 2 && width != 4) || actual.size() % width ||
            actual.size() / width != expected.size()) {
            result.status = TopologyStatus::DomainMismatch;
            return result;
        }
        const auto triangles = expected.size() / 3;
        if (expectedScratch.size() < triangles || actualScratch.size() < triangles) {
            result.status = TopologyStatus::Limit;
            return result;
        }
        const auto read = [&](std::size_t i) {
            std::uint32_t v = 0;
            for (unsigned b = 0; b < width; ++b) {
                v |= static_cast<std::uint32_t>(actual[i * width + b]) << (8 * b);
            }
            return v;
        };
        auto hash = std::uint64_t{0xCBF29CE484222325ull};
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const auto v = read(i);
            if (expected[i] >= vertices || v >= vertices) {
                result.status = TopologyStatus::InvalidIndex;
                result.firstMismatch = static_cast<std::uint32_t>(i);
                result.expectedIndex = expected[i];
                result.actualIndex = v;
                return result;
            }
            for (unsigned b = 0; b < 4; ++b) {
                hash = (hash ^ static_cast<std::uint8_t>(v >> (b * 8))) * 0x100000001B3ull;
            }
            if (v != expected[i] && result.firstMismatch == std::numeric_limits<std::uint32_t>::max()) {
                result.firstMismatch = static_cast<std::uint32_t>(i);
                result.expectedIndex = expected[i];
                result.actualIndex = v;
            }
        }
        result.actualHash = hash;
        if (result.firstMismatch == std::numeric_limits<std::uint32_t>::max()) {
            result.status = TopologyStatus::Exact;
            return result;
        }
        const auto same = [&](bool oriented) {
            auto a = expectedScratch.first(triangles);
            auto b = actualScratch.first(triangles);
            for (std::size_t i = 0; i < triangles; ++i) {
                const auto j = 3 * i;
                a[i] = Key({expected[j], expected[j+1], expected[j+2]}, oriented);
                b[i] = Key({read(j), read(j+1), read(j+2)}, oriented);
            }
            std::ranges::sort(a);
            std::ranges::sort(b);
            return std::ranges::equal(a, b);
        };
        result.status = same(true) ? TopologyStatus::OrientedMultiset :
            same(false) ? TopologyStatus::UnorientedMultiset : TopologyStatus::ConnectivityDifferent;
        return result;
    }
}
