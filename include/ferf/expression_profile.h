#pragma once

#include "ferf/channel_catalog.h"
#include "ferf/packed_diff.h"
#include "ferf/tri_resource.h"
#include <array>
#include <string>

namespace ferf
{
    using TargetMorphId = std::string;
    enum class EdgeResponse { Linear };
    struct ExpressionEdge
    {
        std::uint32_t source;
        TargetMorphId target;
        float gain;
        EdgeResponse response = EdgeResponse::Linear;
    };

    struct ExpressionProfile
    {
        float gain = 1;
        std::vector<ExpressionEdge> edges;
    };

    inline constexpr std::size_t kTargetLimit = 64;
    enum class BatchAction { Invalid, NativeFallback, Compose };
    struct BatchPlan
    {
        BatchAction action = BatchAction::Invalid;
        std::uint64_t present = 0, positive = 0;
        std::array<float, kTargetLimit> weights{};
        const class DeltaCache* owner = nullptr;
    };

    class DeltaCache
    {
    public:
        static std::optional<DeltaCache> Compile(const ExpressionProfile&, const TriResource&, std::uint64_t topology);
        std::size_t Size() const noexcept { return targets.size(); }
        std::string_view Id(std::size_t index) const { return targets.at(index).id; }
        const PackedDiff& Payload(std::size_t index) const { return targets.at(index).packed; }
        BatchPlan Evaluate(const std::array<float, kNativeChannelCount>&,
                           const std::array<bool, kNativeChannelCount>&) const noexcept;
        bool Compose(const BatchPlan&, std::span<const float>, std::span<float>) const noexcept;
        bool Reference(const BatchPlan&, std::span<const float>, std::span<float>) const noexcept;

    private:
        struct Vertex { std::uint32_t offset; std::array<std::int16_t, 3> xyz; };
        struct Target { TargetMorphId id; PackedDiff packed; std::vector<Vertex> vertices; };
        struct Edge { std::uint32_t source; std::size_t target; float gain; };
        bool Prepare(const BatchPlan&, std::span<const float>, std::span<float>) const noexcept;
        std::vector<Target> targets;
        std::vector<Edge> edges;
        float gain = 0;
        std::size_t components = 0;
    };
}
