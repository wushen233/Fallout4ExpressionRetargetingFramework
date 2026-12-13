#pragma once

#include "ferf/expression_profile.h"
#include <bit>
#include <cmath>

namespace ferf
{
    struct Policies
    {
        std::uint64_t replace{}, additive{};
        bool Valid() const noexcept
        {
            return !(replace & additive) && !((replace | additive) >> kNativeChannelCount);
        }
    };

    struct Selection
    {
        std::uint64_t preserved{}, replaced{};
        unsigned count{}, retained{};
        bool Add(unsigned source, Policies policy, const BatchPlan& plan) noexcept
        {
            if (!policy.Valid() || source >= kNativeChannelCount || plan.action == BatchAction::Invalid) return false;
            const auto bit = UINT64_C(1) << source;
            if (!(plan.present & bit) || ((preserved | replaced) & bit)) return false;
            ++count;
            if (policy.replace & plan.contributing & bit) replaced |= bit;
            else {
                preserved |= bit;
                ++retained;
            }
            return true;
        }
        bool Complete(Policies policy, const BatchPlan& plan) const noexcept
        {
            return count && replaced == (policy.replace & plan.contributing);
        }
    };

    inline bool ScalarRecord(std::span<float> xyz, std::span<const std::uint8_t> bytes,
                             unsigned packed, unsigned runs, float scale, float weight) noexcept
    {
        if (xyz.empty() || xyz.size() % 3 || packed > xyz.size()/3 || runs > xyz.size()/12 ||
            bytes.size() != std::size_t(packed)*6 + runs || !std::isfinite(scale) ||
            !(weight >= 0 && weight <= 1)) return false;
        const volatile float factor = scale * weight;
        std::size_t cursor = 0, vertex = 0;
        for (unsigned r = 0; r <= runs; ++r) {
            const int run = r == runs ? 1 : std::bit_cast<std::int8_t>(bytes[6ULL*packed+r]);
            if (!run || run == -128) return false;
            const auto length = r == runs ? xyz.size()/3 - vertex : std::size_t(std::abs(run))*4;
            if (length > xyz.size()/3 - vertex || (r == runs && runs && length >= 4)) return false;
            const auto end = vertex + length;
            if (run > 0) {
                for (auto i = vertex*3; i < end*3; ++i) {
                    if (cursor >= 6ULL*packed) return false;
                    const int raw = bytes[cursor] + 256 * bytes[cursor+1];
                    cursor += 2;
                    const volatile float delta = float(raw >= 32768 ? raw-65536 : raw) * factor;
                    xyz[i] += delta;
                    if (!std::isfinite(xyz[i])) return false;
                }
            }
            vertex = end;
        }
        return cursor == 6ULL*packed;
    }
}
