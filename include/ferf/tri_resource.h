#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ferf
{
    struct TriMorphRecord
    {
        std::string name;
        std::uint32_t ordinal = 0;
        float scale = 0.0F;
        std::vector<std::uint8_t> delta;
    };

    struct TriResource
    {
        std::uint32_t vertexCount = 0;
        std::uint32_t triangleCount = 0;
        std::uint64_t topologyHash = 0;
        std::uint64_t neutralHash = 0;
        std::vector<std::uint32_t> triangleIndices;
        std::vector<TriMorphRecord> records;

        [[nodiscard]] const TriMorphRecord* Find(std::string_view name) const noexcept;
    };

    [[nodiscard]] bool ParseTriResource(
        std::span<const std::uint8_t> bytes,
        TriResource& resource,
        std::string& reason);
}
