#include "ferf/retarget_state.h"

#include <algorithm>
#include <cmath>

namespace ferf
{
    RetargetPlanError BuildAdditivePlan(
        std::span<const std::uintptr_t> nativeRecords,
        std::span<const float> nativeWeights,
        std::uintptr_t proxyRecord,
        float proxyWeight,
        RetargetPlan& plan) noexcept
    {
        plan = {};
        if (nativeRecords.size() != nativeWeights.size()) {
            return RetargetPlanError::NativeCount;
        }
        if (nativeRecords.size() > kNativeChannelCount) {
            return RetargetPlanError::NativeCount;
        }
        if (!std::isfinite(proxyWeight) || proxyWeight < 0.0F || proxyWeight > 1.0F) {
            return RetargetPlanError::InvalidWeight;
        }
        for (std::size_t index = 0; index < nativeRecords.size(); ++index) {
            if (nativeRecords[index] == 0) {
                return RetargetPlanError::NativeRecord;
            }
            if (!std::isfinite(nativeWeights[index]) || nativeWeights[index] < 0.0F || nativeWeights[index] > 1.0F) {
                return RetargetPlanError::InvalidWeight;
            }
            plan.records[plan.count++] = { nativeRecords[index], nativeWeights[index], false };
        }
        if (proxyWeight > 0.0F) {
            if (proxyRecord == 0) {
                return RetargetPlanError::ProxyRecord;
            }
            if (plan.count == RetargetPlan::kCapacity) {
                return RetargetPlanError::Capacity;
            }
            plan.records[plan.count++] = { proxyRecord, proxyWeight, true };
            plan.proxyIncluded = true;
        }
        return RetargetPlanError::None;
    }

    ProxyEvalResult EvaluateSingleSource(
        const Graph& graph,
        std::uint32_t sourceChannel,
        std::span<const float> sourceWeights,
        std::span<const bool> present) noexcept
    {
        ProxyEvalResult result;
        if (sourceChannel >= sourceWeights.size() || sourceChannel >= present.size()) {
            return result;
        }
        if (!present[sourceChannel]) {
            result.state = ProxyInputState::Omitted;
            return result;
        }
        const auto source = sourceWeights[sourceChannel];
        if (!std::isfinite(source) || source < 0.0F || source > 1.0F) {
            return result;
        }
        if (source == 0.0F) {
            result.state = ProxyInputState::ExplicitZero;
            return result;
        }
        std::array<Contribution, 1> contribution{};
        const auto count = graph.Evaluate(
            [&] {
                std::array<float, kNativeChannelCount> weights{};
                std::ranges::copy(sourceWeights.first(kNativeChannelCount), weights.begin());
                return weights;
            }(),
            contribution);
        if (count != 1) {
            return result;
        }
        result.state = ProxyInputState::Positive;
        result.weight = contribution[0].weight;
        return result;
    }
}
