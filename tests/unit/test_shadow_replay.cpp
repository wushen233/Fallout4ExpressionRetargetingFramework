#include "ferf/morph_binding.h"
#include "ferf/packed_basis.h"

#include <cmath>
#include <iostream>

static_assert(ferf::PackOgBasis(0.0F) == 0);
static_assert(ferf::PackOgBasis(-0.0F) == 0x8000);
static_assert(ferf::PackOgBasis(1.0F) == 0x3C00);
static_assert(ferf::PackOgBasis(-0.5F) == 0xB800);
static_assert(ferf::PackOgBasis(65536.0F) == 0x7C00);

bool ReplayShadowInputs()
{
    using namespace ferf;
    constexpr auto mouth = "FERF_Test_Mouth_Open";
    constexpr std::uintptr_t proxyRecord = 0x2000;
    constexpr ResourceKey resource{1, 2, 1};
    constexpr GeometryDomain domain{4, 3};
    MorphCatalog catalog;
    for (std::uint32_t index = 0; index < kNativeChannelCount; ++index) {
        if (catalog.Add({
                .name = std::string(FindChannel(index)->canonicalName), .ordinal = index,
                .packedVertexCount = 4, .modelVertexCount = 4,
                .recordAddress = 0x1000u + index, .hasData = true
            }) != BindingError::None) {
            return false;
        }
    }
    if (catalog.Add({.name = mouth, .ordinal = 70, .packedVertexCount = 4,
            .modelVertexCount = 4, .recordAddress = proxyRecord, .hasData = true}) != BindingError::None ||
        catalog.Bind(resource, domain) != BindingError::None) {
        return false;
    }
    Graph graph;
    if (!graph.AddMapping({.sourceChannel = 2, .targetMorph = mouth})) {
        return false;
    }

    BatchPlanner planner;
    std::size_t frames = 0, positive = 0, absent = 0, explicitZero = 0;
    unsigned count = 0;
    while (std::cin >> count) {
        if (count > kNativeChannelCount) {
            return false;
        }
        std::array<float, kNativeChannelCount> source{};
        std::array<bool, kNativeChannelCount> present{};
        std::array<NativeContribution, kNativeChannelCount> native{};
        for (unsigned index = 0; index < count; ++index) {
            unsigned channel = 0;
            float weight = 0;
            if (!(std::cin >> channel >> weight) || channel >= kNativeChannelCount ||
                present[channel] || !std::isfinite(weight) || weight < 0 || weight > 1) {
                return false;
            }
            present[channel] = true;
            source[channel] = weight;
            native[index] = {0x1000u + channel, weight, channel, channel};
        }

        ++frames;
        absent += !present[2];
        explicitZero += present[2] && source[2] == 0;
        positive += present[2] && source[2] > 0;
        std::array<Contribution, 1> output{};
        // A sparse frame with no JawOpen has no authority to neutralize the target.
        const auto proxyCount = present[2] ? graph.Evaluate(source, output) : 0u;
        if (proxyCount != static_cast<std::size_t>(source[2] > 0)) {
            return false;
        }
        std::array<PlannedRecord, kNativeChannelCount + 1> planOutput{};
        for (const auto mode : {PlanMode::Additive, PlanMode::ReplaceMapped}) {
            std::array<bool, kNativeChannelCount> replaced{};
            replaced[2] = present[2] && proxyCount != 0;
            if (planner.Build(catalog, resource, domain, mode, replaced, std::span(native).first(count),
                    std::span(output).first(proxyCount), planOutput) != PlanError::None) {
                return false;
            }
            const auto plan = planner.LastPlan();
            std::size_t cursor = 0;
            for (const auto& original : std::span(native).first(count)) {
                if (mode == PlanMode::ReplaceMapped && replaced[original.sourceChannel]) {
                    continue;
                }
                if (cursor >= plan.size() || plan[cursor].recordAddress != original.recordAddress ||
                    plan[cursor].weight != original.weight || plan[cursor].proxy) {
                    return false;
                }
                ++cursor;
            }
            if (plan.size() != cursor + proxyCount ||
                (proxyCount && (!plan.back().proxy || plan.back().recordAddress != proxyRecord ||
                               plan.back().weight != source[2]))) {
                return false;
            }
        }
    }
    if (!std::cin.eof() || frames == 0) {
        return false;
    }
    std::cout << frames << ' ' << positive << ' ' << absent << ' ' << explicitZero << '\n';
    return true;
}
