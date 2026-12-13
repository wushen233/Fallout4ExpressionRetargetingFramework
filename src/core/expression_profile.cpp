#include "ferf/expression_profile.h"
#include "ferf/numeric_oracle.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

namespace ferf
{
    static bool Unit(float x) noexcept { return std::isfinite(x) && x >= 0 && x <= 1; }

    std::optional<DeltaCache> DeltaCache::Compile(const ExpressionProfile& profile, const TriResource& tri,
                                                  std::uint64_t topology)
    {
        if (!topology || topology != tri.topologyHash || !tri.vertexCount || tri.vertexCount > 65535 ||
            !Unit(profile.gain) || profile.edges.empty() || profile.edges.size() > kNativeChannelCount * kTargetLimit)
            return std::nullopt;

        DeltaCache cache;
        cache.components = tri.vertexCount * 3;
        cache.gain = profile.gain;
        for (const auto& edge : profile.edges) {
            if (edge.source >= kNativeChannelCount || !Unit(edge.gain) || edge.target.empty() ||
                edge.response != EdgeResponse::Linear) return std::nullopt;
            std::size_t index = 0;
            while (index < cache.targets.size() && cache.targets[index].id != edge.target) ++index;
            if (index == cache.targets.size()) {
                const auto* record = tri.Find(edge.target);
                if (index == kTargetLimit || !record ||
                    std::ranges::count(tri.records, edge.target, &TriMorphRecord::name) != 1) return std::nullopt;
                auto packed = CompactPrimaryDiff(record->delta, tri.vertexCount, record->scale);
                if (!packed) return std::nullopt;
                Target target{edge.target, std::move(*packed), {}};
                // Keep entire OG groups, including zero components (signed-zero arithmetic).
                for (std::uint32_t start = 0; start < tri.vertexCount; start += 4) {
                    const auto end = std::min(start + 4, tri.vertexCount);
                    const auto before = target.vertices.size();
                    bool keep = end - start < 4;
                    for (auto v = start; v < end; ++v) {
                        Vertex item{v * 3, {}};
                        std::memcpy(item.xyz.data(), record->delta.data() + v * 6, 6);
                        for (auto c : item.xyz) {
                            const float scaled = c * record->scale;
                            if (!std::isfinite(scaled)) return std::nullopt;
                            keep |= std::abs(scaled) >= 0.01F;
                        }
                        target.vertices.push_back(item);
                    }
                    if (!keep) target.vertices.resize(before);
                }
                cache.targets.push_back(std::move(target));
            }
            cache.edges.push_back({edge.source, index, edge.gain});
        }
        return cache;
    }

    BatchPlan DeltaCache::Evaluate(const std::array<float, kNativeChannelCount>& input,
                                   const std::array<bool, kNativeChannelCount>& mask) const noexcept
    {
        BatchPlan plan;
        if (edges.empty()) return {};
        for (std::size_t i = 0; i < input.size(); ++i) {
            if (!mask[i]) continue;
            if (!Unit(input[i])) return {};
            plan.present |= UINT64_C(1) << i;
            if (input[i] > 0) plan.positive |= UINT64_C(1) << i;
        }
        std::array<double, kTargetLimit> sums{};
        for (const auto& e : edges) {
            if (mask[e.source]) sums[e.target] += static_cast<double>(input[e.source]) * e.gain;
        }
        plan.action = BatchAction::NativeFallback;
        plan.owner = this;
        for (std::size_t i = 0; i < targets.size(); ++i) {
            plan.weights[i] = static_cast<float>(std::min(1.0, sums[i] * gain));
            if (plan.weights[i] > 0) plan.action = BatchAction::Compose;
        }
        for (const auto& e : edges)
            if (mask[e.source] && input[e.source] > 0 && e.gain > 0 && plan.weights[e.target] > 0 &&
                static_cast<float>(static_cast<double>(input[e.source]) * e.gain * gain) > 0)
                plan.contributing |= UINT64_C(1) << e.source;
        return plan;
    }

    bool DeltaCache::Prepare(const BatchPlan& plan, std::span<const float> native, std::span<float> out) const noexcept
    {
        if (plan.owner != this || !components || native.size() != components || out.size() != components) return false;
        const std::less<const float*> less;
        if (less(native.data(), out.data() + components) && less(out.data(), native.data() + components)) return false;
        bool active = false;
        for (std::size_t i = 0; i < plan.weights.size(); ++i) {
            if (!Unit(plan.weights[i]) || (i >= targets.size() && plan.weights[i] != 0)) return false;
            active |= plan.weights[i] > 0;
        }
        if (plan.action != (active ? BatchAction::Compose : BatchAction::NativeFallback)) return false;
        for (std::size_t i = 0; i < components; ++i) {
            if (!std::isfinite(native[i])) return false;
            out[i] = native[i];
        }
        return true;
    }

    bool DeltaCache::Compose(const BatchPlan& plan, std::span<const float> native, std::span<float> out) const noexcept
    {
        if (!Prepare(plan, native, out)) return false;
        for (std::size_t i = 0; i < targets.size(); ++i) {
            if (!plan.weights[i]) continue;
            const auto& target = targets[i];
            const volatile float scale = target.packed.scale * plan.weights[i];
            for (const auto& v : target.vertices) {
                for (unsigned axis = 0; axis < 3; ++axis) {
                    const volatile float delta = v.xyz[axis] * scale;
                    auto& value = out[v.offset + axis];
                    value += delta;
                    if (!std::isfinite(value)) return false;
                }
            }
        }
        return true;
    }

    bool DeltaCache::Reference(const BatchPlan& plan, std::span<const float> native, std::span<float> out) const noexcept
    {
        if (!Prepare(plan, native, out)) return false;
        for (std::size_t i = 0; i < targets.size(); ++i) {
            const auto& p = targets[i].packed;
            if (plan.weights[i] && !ApplyOgDiff(out, p.bytes, p.modelVertices, p.packedVertices,
                                               p.runCount, p.scale, plan.weights[i])) return false;
        }
        return true;
    }
}
