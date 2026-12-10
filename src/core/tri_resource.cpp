#include "ferf/tri_resource.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace ferf
{
    namespace
    {
        constexpr std::uint32_t kHeaderSize = 0x40;
        constexpr std::uint32_t kMaxVertices = 100000;
        constexpr std::uint32_t kMaxTriangles = 200000;
        constexpr std::uint32_t kMaxMorphs = 512;
        constexpr std::uint32_t kMaxNameLength = 256;

        template<class T>
        bool Read(std::span<const std::uint8_t> bytes, std::size_t offset, T& value) noexcept
        {
            if (offset > bytes.size() || sizeof(T) > bytes.size() - offset) {
                return false;
            }
            std::memcpy(&value, bytes.data() + offset, sizeof(T));
            return true;
        }

        std::uint64_t Fnv1a(std::span<const std::uint8_t> bytes) noexcept
        {
            auto hash = std::uint64_t{ 0xCBF29CE484222325ull };
            for (const auto byte : bytes) {
                hash = (hash ^ byte) * 0x100000001B3ull;
            }
            return hash;
        }
    }

    const TriMorphRecord* TriResource::Find(std::string_view name) const noexcept
    {
        const auto found = std::ranges::find(records, name, &TriMorphRecord::name);
        return found == records.end() ? nullptr : &*found;
    }

    bool ParseTriResource(
        std::span<const std::uint8_t> bytes,
        TriResource& resource,
        std::string& reason)
    {
        resource = {};
        if (bytes.size() < kHeaderSize || std::memcmp(bytes.data(), "FRTRI003", 8) != 0) {
            reason = "not an FRTRI003 file";
            return false;
        }
        auto header = bytes;
        std::uint32_t morphCount = 0;
        if (!Read(header, 0x08, resource.vertexCount) ||
            !Read(header, 0x0C, resource.triangleCount) ||
            !Read(header, 0x24, morphCount)) {
            reason = "truncated TRI header";
            return false;
        }
        if (resource.vertexCount == 0 || resource.vertexCount > kMaxVertices ||
            resource.triangleCount == 0 || resource.triangleCount > kMaxTriangles ||
            morphCount == 0 || morphCount > kMaxMorphs) {
            reason = "TRI dimensions outside supported bounds";
            return false;
        }

        const auto vertexBytes = static_cast<std::size_t>(resource.vertexCount) * 12;
        const auto indexBytes = static_cast<std::size_t>(resource.triangleCount) * 12;
        const auto uvBytes = static_cast<std::size_t>(resource.vertexCount) * 8;
        if (kHeaderSize + vertexBytes + indexBytes + uvBytes + indexBytes > bytes.size()) {
            reason = "TRI mesh data is truncated";
            return false;
        }
        const auto positions = bytes.subspan(kHeaderSize, vertexBytes);
        const auto indices = bytes.subspan(kHeaderSize + vertexBytes, indexBytes);
        resource.neutralHash = Fnv1a(positions);
        resource.topologyHash = Fnv1a(indices);
        resource.triangleIndices.resize(indexBytes / sizeof(std::uint32_t));
        std::memcpy(resource.triangleIndices.data(), indices.data(), indexBytes);
        if (std::ranges::any_of(resource.triangleIndices, [&](auto i) { return i >= resource.vertexCount; })) {
            reason = "TRI triangle index outside vertex domain";
            resource = {};
            return false;
        }

        std::size_t offset = kHeaderSize + vertexBytes + indexBytes + uvBytes + indexBytes;
        const auto deltaBytes = static_cast<std::size_t>(resource.vertexCount) * 6;
        resource.records.reserve(morphCount);
        for (std::uint32_t ordinal = 0; ordinal < morphCount; ++ordinal) {
            std::uint32_t nameLength = 0;
            if (!Read(bytes, offset, nameLength)) {
                reason = "truncated morph name length";
                return false;
            }
            offset += sizeof(nameLength);
            if (nameLength == 0 || nameLength > kMaxNameLength ||
                nameLength > bytes.size() - offset) {
                reason = "invalid morph name length";
                return false;
            }
            const auto* rawName = reinterpret_cast<const char*>(bytes.data() + offset);
            const auto terminator = std::find(rawName, rawName + nameLength, '\0');
            if (terminator == rawName || terminator == rawName + nameLength) {
                reason = "morph name is not terminated";
                return false;
            }
            const auto name = std::string(rawName, terminator);
            offset += nameLength;

            float scale = 0.0F;
            if (!Read(bytes, offset, scale) || !std::isfinite(scale)) {
                reason = "invalid morph scale";
                return false;
            }
            offset += sizeof(scale);
            if (deltaBytes > bytes.size() - offset) {
                reason = "truncated morph delta";
                return false;
            }
            TriMorphRecord record{
                .name = name,
                .ordinal = ordinal,
                .scale = scale,
                .delta = std::vector<std::uint8_t>(
                    bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                    bytes.begin() + static_cast<std::ptrdiff_t>(offset + deltaBytes))
            };
            offset += deltaBytes;
            if (resource.Find(name)) {
                reason = "duplicate morph name";
                return false;
            }
            resource.records.push_back(std::move(record));
        }
        if (offset != bytes.size()) {
            reason = "unexpected trailing TRI data";
            resource = {};
            return false;
        }
        return true;
    }
}
