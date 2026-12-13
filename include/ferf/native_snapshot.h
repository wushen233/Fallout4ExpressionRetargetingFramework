#pragma once

#include "ferf/channel_catalog.h"
#include "ferf/diagnostic_capture.h"

#include <cmath>

namespace ferf::diagnostics
{
    inline void CopyNativeSnapshot(
        TraceEvent& event, const std::uint32_t* indices, const float* weights,
        std::uintptr_t stackLow, std::uintptr_t stackHigh) noexcept
    {
        const bool single = event.site == Site::SingleDispatch;
        if (event.count == 0 && !single) {
            event.snapshotStatus = SnapshotStatus::EmptyInput;
            return;
        }
        if ((single && event.count != 1) || event.count > kNativeChannelCount ||
            (!single && event.site != Site::BatchDispatch)) {
            event.snapshotStatus = SnapshotStatus::InvalidCount;
            return;
        }
        const auto first = reinterpret_cast<std::uintptr_t>(indices);
        const auto second = reinterpret_cast<std::uintptr_t>(weights);
        const std::size_t extent = event.count * sizeof(float);
        const auto separation = single ? 8u : 0xE0u;
        if (first == 0 || second == 0 || first % alignof(std::uint32_t) != 0 ||
            first < stackLow || second > stackHigh || second < first ||
            second - first != separation || extent > stackHigh - second) {
            event.snapshotStatus = SnapshotStatus::InvalidStack;
            return;
        }
        for (std::size_t index = 0; index < event.count; ++index) {
            const auto channel = indices[index];
            if (channel >= kNativeChannelCount) {
                event.snapshotStatus = SnapshotStatus::InvalidIndex;
                return;
            }
            const auto weight = weights[index];
            if (!std::isfinite(weight)) {
                event.snapshotStatus = SnapshotStatus::Nonfinite;
                return;
            }
            event.indices[index] = channel;
            event.weights[index] = weight;
        }
        event.nativeCount = static_cast<std::uint8_t>(event.count);
        event.nativeSnapshot = true;
        event.snapshotStatus = SnapshotStatus::Available;
    }
}
