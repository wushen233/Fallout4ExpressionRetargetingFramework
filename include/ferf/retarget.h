#pragma once

#include "ferf/channel_catalog.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ferf
{
    enum class ResponseCurve : std::uint8_t
    {
        Linear,
        Quadratic,
        Cubic,
        Smoothstep
    };

    struct Mapping
    {
        std::uint32_t sourceChannel = 0;
        std::string targetMorph;
        float scale = 1.0F;
        float bias = 0.0F;
        float threshold = 0.0F;
        float clampMin = 0.0F;
        float clampMax = 1.0F;
        bool invert = false;
        ResponseCurve curve = ResponseCurve::Linear;
        bool enabled = true;
    };

    struct Contribution
    {
        std::string_view targetMorph;
        float weight = 0.0F;
    };

    class Graph
    {
    public:
        [[nodiscard]] bool AddMapping(Mapping a_mapping);
        void Clear() noexcept;
        [[nodiscard]] std::span<const Mapping> Mappings() const noexcept;
        [[nodiscard]] std::size_t Evaluate(
            const std::array<float, kNativeChannelCount>& a_sourceWeights,
            std::span<Contribution> a_output) const;

    private:
        std::vector<Mapping> _mappings;
    };

    [[nodiscard]] float ApplyResponse(float a_value, const Mapping& a_mapping) noexcept;
}
