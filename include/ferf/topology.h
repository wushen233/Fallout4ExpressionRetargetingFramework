#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <limits>

namespace ferf
{
    enum class TopologyStatus : std::uint8_t
    {
        NotAttempted = 0, Exact = 1, OrientedMultiset = 2, UnorientedMultiset = 3,
        ConnectivityDifferent = 4, InvalidIndex = 5, DomainMismatch = 6,
        NoRenderer = 7, NoIndexBuffer = 8, NoCpuData = 9, InvalidCpuData = 10,
        PendingCopy = 11, OffsetUnqualified = 12, InvalidSize = 13,
        Unreadable = 14, MetadataChanged = 15, Limit = 16
    };

    struct CpuIndexWindow
    {
        TopologyStatus status = TopologyStatus::NotAttempted;
        std::uintptr_t source = 0;
        std::uint32_t bytes = 0;
        std::uint32_t width = 0;
    };

    // Flags: invalidCPU=1, heapAllocated=2, pendingCopy=4, pendingRequests=8,
    // audited OG layout=16, GPU buffer present=32.
    [[nodiscard]] CpuIndexWindow SelectCpuIndexWindow(
        std::uintptr_t data, std::uint32_t dataSize, std::uint32_t capacity,
        std::uint32_t gpuOffset, std::uint32_t triangles, std::uint8_t flags,
        std::size_t maxBytes) noexcept;

    struct TopologyResult
    {
        TopologyStatus status = TopologyStatus::NotAttempted;
        std::uint64_t actualHash = 0;
        std::uint32_t firstMismatch = std::numeric_limits<std::uint32_t>::max();
        std::uint32_t expectedIndex = 0;
        std::uint32_t actualIndex = 0;
    };

    // Caller provides bounded scratch; no heap allocation in the observer.
    // Reordered/winding-equivalent triangles are evidence only, not Exact.
    [[nodiscard]] TopologyResult CompareTopology(
        std::span<const std::uint32_t> expected,
        std::span<const std::uint8_t> actual, std::uint32_t width,
        std::uint32_t vertices, std::span<std::uint64_t> expectedScratch,
        std::span<std::uint64_t> actualScratch) noexcept;
}
