#include "ferf/replacement.h"
#include "ferf/retarget_manifest.h"
#include "ferf/expression_profile.h"
#include "ferf/controlled_commit.h"
#include "ferf/packed_basis.h"
#include "ferf/numeric_oracle.h"
#include "ferf/resource_binding.h"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>

#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "batch check failed at %d\n", __LINE__); return false; } } while (false)

bool TestExpressionProfile()
{
    using namespace ferf;
    ObservedBinding original{};
    original.tokens.fill(1);
    REQUIRE(SameApplicationDomain(original, original, 1, 1, 7, 7, false));
    REQUIRE(!SameApplicationDomain(original, original, 1, 1, 7, 8, false));
    REQUIRE(!SameApplicationDomain(original, original, 1, 1, 7, 7, true));
    REQUIRE(!SameApplicationDomain(original, original, 1, 2, 7, 7, false));
    for (std::size_t i = 0; i < original.tokens.size(); ++i) {
        auto changed = original;
        changed.tokens[i]++;
        REQUIRE(!SameApplicationDomain(original, changed, 1, 1, 7, 7, false));
    }
    ExpressionProfile batch{0.25F, {{41,"FERF_Test_Mouth_Open",1}, {18,"FERF_Test_RUprLipUp",1},
        {41,"FERF_Test_RUprLipUp",0.5F}, {18,"FERF_Test_Mouth_Open",0.5F}}};
    REQUIRE(PinnedBatch(batch));
    for (auto& edge : batch.edges) {
        auto saved = edge;
        edge.gain = 0.125F;
        REQUIRE(!PinnedBatch(batch));
        edge = saved;
        edge.source++;
        REQUIRE(!PinnedBatch(batch));
        edge = saved;
    }
    TriResource tri;
    tri.vertexCount = 33;
    tri.topologyHash = 17;
    ExpressionProfile profile{0.25F, {}};
    std::array<float, kNativeChannelCount> input{};
    std::array<bool, kNativeChannelCount> present{};
    std::array<float, 99> native{}, out{}, reference{};
    native.fill(-0.0F);
    std::mt19937 random(719);
    for (unsigned n : {1u, 2u, 4u, 8u, 16u, 32u, 54u}) {
        while (tri.records.size() < n) {
            auto i = static_cast<unsigned>(tri.records.size());
            auto name = "target" + std::to_string(i);
            TriMorphRecord r{name, i, 0.003F, std::vector<std::uint8_t>(198)};
            for (unsigned j = 0; j < 99; ++j) {
                if (i % 2 && j >= 3 && j < 96) continue;
                auto c = static_cast<std::int16_t>(static_cast<int>(random() % 500) - 250);
                std::memcpy(r.delta.data() + j * 2, &c, 2);
            }
            tri.records.push_back(r);
            profile.edges.push_back({i, name, 1});
            if (i) profile.edges.push_back({i, "target0", 0.5F});
            present[i] = true;
        }
        const auto cache = DeltaCache::Compile(profile, tri, 17);
        REQUIRE(cache && cache->Size() == n);
        REQUIRE(cache->Id(n - 1) == tri.records.back().name);
        for (int k = 0; k < 64; ++k) {
            double sum = 0;
            for (unsigned i = 0; i < n; ++i) {
                input[i] = static_cast<float>(random() % 1025) / 1024;
                sum += input[i] * (i ? 0.5 : 1.0);
            }
            auto plan = cache->Evaluate(input, present);
            REQUIRE(plan.weights[0] == static_cast<float>(std::min(1.0, sum * 0.25)));
            REQUIRE(cache->Compose(plan, native, out) && cache->Reference(plan, native, reference));
            REQUIRE(cache->Compose(plan, native, out));
            REQUIRE(std::memcmp(out.data(), reference.data(), sizeof(out)) == 0);
            for (unsigned i = 0; i < out.size(); ++i) REQUIRE(PackOgBasis(out[i]) == PackOgBasis(reference[i]));
            if (n == 1 && input[0] > 0) {
                REQUIRE(plan.weights[0] == ControlledWeight(input[0], 0.25F));
                REQUIRE(CompareOwnedCommit(native, out, reference, cache->Payload(0),
                    plan.weights[0]).status == OwnedCommitStatus::Exact);
            }
            REQUIRE(!cache->Compose(plan, out, out));
            plan.weights[0] = 2;
            REQUIRE(!cache->Compose(plan, native, out));
        }
    }
    const auto cache = DeltaCache::Compile(profile, tri, 17);
    REQUIRE(cache && !DeltaCache::Compile(profile, tri, 18));
    for (float bad : {-1.F, 1.01F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        input[53] = bad;
        REQUIRE(cache->Evaluate(input, present).action == BatchAction::Invalid);
        profile.gain = bad;
        REQUIRE(!DeltaCache::Compile(profile, tri, 17));
    }
    profile.gain = 1;
    profile.edges[0].source = 54;
    REQUIRE(!DeltaCache::Compile(profile, tri, 17));
    profile.edges[0].source = 0;
    tri.records.back().delta.pop_back();
    REQUIRE(!DeltaCache::Compile(profile, tri, 17));
    input.fill(0);
    input[1] = 1;
    REQUIRE(cache->Evaluate(input, present).action == BatchAction::Compose);
    input[1] = 0;
    for (bool explicitZero : {true, false}) {
        ControlledCommitSession session(true, true);
        present[0] = true;
        input[0] = 1;
        REQUIRE(cache->Evaluate(input, present).positive == 1 && session.Select(true) && session.Finish(true));
        present[0] = explicitZero;
        input[0] = explicitZero ? 0.F : 1.F;
        const auto fallback = cache->Evaluate(input, present);
        REQUIRE(bool(fallback.present & 1) == explicitZero && !fallback.positive);
        REQUIRE(fallback.action == BatchAction::NativeFallback && cache->Compose(fallback, native, out));
        REQUIRE(session.Recover(std::memcmp(native.data(), out.data(), sizeof(out)) == 0));
        REQUIRE(!session.Select(true));
        present[0] = true;
        input[0] = 1;
        REQUIRE(session.Rearm(cache->Evaluate(input, present).action == BatchAction::Compose));
        REQUIRE(session.Select(true) && session.Finish(true));
        REQUIRE(!session.Recover(false) && !session.Rearm(true) && !session.Select(true));
    }
    tri.records.resize(2);
    tri.records[0].name = batch.edges[0].target;
    tri.records[1].name = batch.edges[1].target;
    auto strict = DeltaCache::Compile(batch, tri, 17);
    REQUIRE(strict);
    present.fill(false);
    present[41] = present[18] = true;
    input[41] = 1;
    input[18] = 0.25F;
    auto asym = strict->Evaluate(input, present);
    REQUIRE(asym.weights[0] == 0.28125F && asym.weights[1] == 0.1875F);
    for (unsigned k = 0; k < 4096; ++k) {
        REQUIRE(strict->Compose(asym, native, out) && strict->Reference(asym, native, reference));
        REQUIRE(std::memcmp(out.data(), reference.data(), sizeof(out)) == 0);
    }
    input[18] = 0;
    REQUIRE(strict->Evaluate(input, present).weights[1] == 0.125F);
    batch.edges.resize(2);
    auto split = DeltaCache::Compile(batch, tri, 17);
    REQUIRE(split && split->Evaluate(input, present).weights[1] == 0);
    diagnostics::Counter timer;
    for (unsigned i=0; i<13; ++i) {
        const auto edge = 1000ULL << i;
        REQUIRE(diagnostics::TimingBin(edge-1) == i && diagnostics::TimingBin(edge) == i+1);
        timer.Add(edge-1);
        timer.Add(edge);
    }
    auto snapshot = timer.Snapshot();
    REQUIRE(snapshot.count == 26 && snapshot.maximum == 4096000 && snapshot.total == 16381987);
    for (unsigned i=0; i<14; ++i) REQUIRE(snapshot.buckets[i] == (i && i<13 ? 2 : 1));
    Policies policy{1ULL<<41, 1ULL<<18};
    REQUIRE(policy.Valid());
    present[2] = true;
    input[2] = 1;
    for (unsigned i=0; i<5; ++i) {
        present[41] = i != 3;
        input[41] = i == 1 ? 0.F : 1.F;
        auto plan = split->Evaluate(input, present);
        Selection sel{};
        REQUIRE(sel.Add(2,policy,plan) && !sel.Add(2,policy,plan));
        REQUIRE(sel.Add(18,policy,plan));
        REQUIRE(sel.Add(41,policy,plan) == present[41]);
        REQUIRE(sel.Complete(policy,plan) && (sel.preserved & 4));
        REQUIRE(sel.replaced == (i%2 ? 0 : policy.replace));
        REQUIRE(!sel.Add(54,policy,plan));
    }
    auto shared = batch;
    shared.gain = 1;
    shared.edges[1].target = shared.edges[0].target;
    shared.edges.push_back(shared.edges[0]);
    input[41] = input[18] = 1;
    auto saturated = DeltaCache::Compile(shared, tri, 17);
    REQUIRE(saturated && saturated->Evaluate(input,present).weights[0] == 1);
    for (float gain : {0.F, std::bit_cast<float>(1u)}) {
        shared.edges[0].gain = shared.edges[2].gain = gain;
        input[41] = 0.125F;
        auto tiny = DeltaCache::Compile(shared, tri, 17);
        REQUIRE(tiny);
        const auto plan = tiny->Evaluate(input,present);
        REQUIRE(plan.weights[0] == 1 && !(plan.contributing & policy.replace));
        Selection selection{};
        REQUIRE(selection.Add(41,policy,plan) && selection.preserved == policy.replace);
    }
    shared.edges[2].target = "missing";
    REQUIRE(!DeltaCache::Compile(shared,tri,17));
    auto filtered = native;
    auto scalar = native;
    for (unsigned i=0; i<2; ++i) {
        const auto& rec = split->Payload(i);
        REQUIRE(ApplyOgDiff(filtered,rec.bytes,rec.modelVertices,rec.packedVertices,rec.runCount,rec.scale,0.5F));
        REQUIRE(ScalarRecord(scalar,rec.bytes,rec.packedVertices,rec.runCount,rec.scale,0.5F));
        REQUIRE(filtered == scalar);
    }
    REQUIRE(split->Compose(split->Evaluate(input,present),filtered,out));
    REQUIRE(split->Reference(split->Evaluate(input,present),scalar,reference));
    REQUIRE(out == reference);
    return true;
}
