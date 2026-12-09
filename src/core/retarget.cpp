#include "ferf/retarget.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ferf
{
    namespace
    {
        [[nodiscard]] float ApplyCurve(float a_value, ResponseCurve a_curve) noexcept
        {
            const auto value = std::clamp(a_value, 0.0F, 1.0F);
            switch (a_curve) {
            case ResponseCurve::Quadratic:
                return value * value;
            case ResponseCurve::Cubic:
                return value * value * value;
            case ResponseCurve::Smoothstep:
                return value * value * (3.0F - 2.0F * value);
            case ResponseCurve::Linear:
            default:
                return value;
            }
        }
    }

    bool Graph::AddMapping(Mapping a_mapping)
    {
        if (a_mapping.targetMorph.empty()) {
            return false;
        }
        if (a_mapping.sourceChannel >= kNativeChannelCount) {
            return false;
        }
        if (a_mapping.clampMin > a_mapping.clampMax) {
            return false;
        }
        if (a_mapping.threshold < 0.0F || a_mapping.threshold >= 1.0F) {
            return false;
        }
        _mappings.push_back(std::move(a_mapping));
        return true;
    }

    void Graph::Clear() noexcept
    {
        _mappings.clear();
    }

    std::span<const Mapping> Graph::Mappings() const noexcept
    {
        return _mappings;
    }

    float ApplyResponse(float a_value, const Mapping& a_mapping) noexcept
    {
        auto value = a_mapping.invert ? 1.0F - a_value : a_value;
        if (value <= a_mapping.threshold) {
            return 0.0F;
        }
        if (a_mapping.threshold > 0.0F) {
            value = (value - a_mapping.threshold) / (1.0F - a_mapping.threshold);
        }
        value = ApplyCurve(value, a_mapping.curve);
        value = value * a_mapping.scale + a_mapping.bias;
        return std::clamp(value, a_mapping.clampMin, a_mapping.clampMax);
    }

    std::size_t Graph::Evaluate(
        const std::array<float, kNativeChannelCount>& a_sourceWeights,
        std::span<Contribution> a_output) const
    {
        std::size_t count = 0;
        for (const auto& mapping : _mappings) {
            if (!mapping.enabled) {
                continue;
            }
            const auto weight = ApplyResponse(a_sourceWeights[mapping.sourceChannel], mapping);
            if (weight == 0.0F) {
                continue;
            }

            bool merged = false;
            for (std::size_t index = 0; index < count; ++index) {
                if (a_output[index].targetMorph == mapping.targetMorph) {
                    a_output[index].weight += weight;
                    merged = true;
                    break;
                }
            }
            if (merged) {
                continue;
            }
            if (count >= a_output.size()) {
                break;
            }
            a_output[count++] = Contribution{ mapping.targetMorph, weight };
        }
        return count;
    }
}
