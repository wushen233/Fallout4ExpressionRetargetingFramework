#pragma once

#include "ferf/retarget.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ferf
{
    enum class RetargetPlanError : std::uint8_t
    {
        None,
        NativeCount,
        ProxyCount,
        NativeRecord,
        ProxyRecord,
        InvalidWeight,
        Capacity
    };

    struct RetargetPlanRecord
    {
        std::uintptr_t recordAddress = 0;
        float weight = 0.0F;
        bool proxy = false;
    };

    struct RetargetPlan
    {
        static constexpr std::size_t kCapacity = kNativeChannelCount + 1;
        std::array<RetargetPlanRecord, kCapacity> records{};
        std::size_t count = 0;
        bool proxyIncluded = false;
    };

    [[nodiscard]] RetargetPlanError BuildAdditivePlan(
        std::span<const std::uintptr_t> nativeRecords,
        std::span<const float> nativeWeights,
        std::uintptr_t proxyRecord,
        float proxyWeight,
        RetargetPlan& plan) noexcept;

    enum class ProxyInputState : std::uint8_t
    {
        Omitted,
        ExplicitZero,
        Positive
    };

    struct ProxyEvalResult
    {
        ProxyInputState state = ProxyInputState::Omitted;
        float weight = 0.0F;
    };

    [[nodiscard]] ProxyEvalResult EvaluateSingleSource(
        const Graph& graph,
        std::uint32_t sourceChannel,
        std::span<const float> sourceWeights,
        std::span<const bool> present) noexcept;
}
