#include "ferf/retarget_state.h"
#include "ferf/packed_diff.h"
#include "ferf/tri_resource.h"
#include "ferf/topology.h"
#include "ferf/numeric_oracle.h"
#include "ferf/packed_basis.h"
#include "ferf/resource_binding.h"
#include "ferf/controlled_commit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace
{
    std::vector<std::uint8_t> BuildTri()
    {
        constexpr std::uint32_t vertices = 4;
        constexpr std::uint32_t triangles = 4;
        const std::string name = "JawOpen";
        const auto record = [&] {
            std::vector<std::uint8_t> bytes;
            const auto append = [&](const void* data, std::size_t size) {
                const auto* begin = static_cast<const std::uint8_t*>(data);
                bytes.insert(bytes.end(), begin, begin + size);
            };
            const auto nameLength = static_cast<std::uint32_t>(name.size() + 1);
            append(&nameLength, sizeof(nameLength));
            append(name.c_str(), nameLength);
            const float scale = 0.01F;
            append(&scale, sizeof(scale));
            const std::array<std::int16_t, 12> delta{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
            append(delta.data(), sizeof(delta));
            return bytes;
        }();
        std::vector<std::uint8_t> bytes(0x40, 0);
        std::memcpy(bytes.data(), "FRTRI003", 8);
        const std::array<std::uint32_t, 10> header{
            vertices, triangles, 0, 0, 0, vertices, 1, 1, 0, 0
        };
        std::memcpy(bytes.data() + 8, header.data(), header.size() * sizeof(std::uint32_t));
        for (std::uint32_t vertex = 0; vertex < vertices; ++vertex) {
            const std::array<float, 3> position{
                static_cast<float>(vertex), static_cast<float>(vertex + 1), static_cast<float>(vertex + 2)
            };
            const auto* raw = reinterpret_cast<const std::uint8_t*>(position.data());
            bytes.insert(bytes.end(), raw, raw + sizeof(position));
        }
        for (std::uint32_t triangle = 0; triangle < triangles; ++triangle) {
            const std::array<std::uint32_t, 3> index{ 0, 1, 2 };
            const auto* raw = reinterpret_cast<const std::uint8_t*>(index.data());
            bytes.insert(bytes.end(), raw, raw + sizeof(index));
        }
        for (std::uint32_t vertex = 0; vertex < vertices; ++vertex) {
            const std::array<float, 2> uv{ 0.0F, 0.0F };
            const auto* raw = reinterpret_cast<const std::uint8_t*>(uv.data());
            bytes.insert(bytes.end(), raw, raw + sizeof(uv));
        }
        for (std::uint32_t triangle = 0; triangle < triangles; ++triangle) {
            const std::array<std::uint32_t, 3> index{ 0, 1, 2 };
            const auto* raw = reinterpret_cast<const std::uint8_t*>(index.data());
            bytes.insert(bytes.end(), raw, raw + sizeof(index));
        }
        bytes.insert(bytes.end(), record.begin(), record.end());
        return bytes;
    }
}

bool TestTriResourceAndExecutor()
{
    using namespace ferf;
    std::array<std::uint8_t, 54> raw{};
    std::fill_n(raw.begin() + 24, 24, 1);
    raw[48] = 7;
    const auto compacted = CompactPrimaryDiff(raw, 9, 0.01F);
    if (!compacted || compacted->packedVertices != 5 || compacted->runCount != 2 ||
        compacted->bytes.size() != 32 || compacted->bytes[24] != 7 ||
        compacted->bytes[30] != 0xFF || compacted->bytes[31] != 1 ||
        !compacted->Matches(9, 5, 2, 0.01F, compacted->bytes)) {
        return false;
    }
    auto altered = compacted->bytes;
    altered[1] ^= 1;
    if (compacted->Matches(9, 5, 2, 0.01F, altered) ||
        compacted->Matches(9, 5, 2, std::numeric_limits<float>::quiet_NaN(), compacted->bytes) ||
        CompactPrimaryDiff(std::span(raw).first(raw.size() - 1), 9, 0.01F)) {
        return false;
    }
    if (!NativeOracleAdmitted(true,true,true,true,1) ||
        NativeOracleAdmitted(false,true,true,true,1) || NativeOracleAdmitted(true,false,true,true,1) ||
        NativeOracleAdmitted(true,true,false,true,1) || NativeOracleAdmitted(true,true,true,false,1) ||
        NativeOracleAdmitted(true,true,true,true,0) || NativeOracleAdmitted(true,true,true,true,2) ||
        SelectProxyShadow(ProxyInputState::Omitted,false) != ProxyShadowStatus::SkippedOmitted ||
        SelectProxyShadow(ProxyInputState::ExplicitZero,false) != ProxyShadowStatus::SkippedZero ||
        SelectProxyShadow(ProxyInputState::Positive,false) != ProxyShadowStatus::PositiveNoPlan ||
        SelectProxyShadow(ProxyInputState::Positive,true) != ProxyShadowStatus::Prepared) { return false; }
    if (DecodeOgBasis(0x3C00) != 1.0F || DecodeOgBasis(0xBC00) != -1.0F ||
        DecodeOgBasis(0x0001) != 0x1p-24F || DecodeOgBasis(0x7C00) != 65536.0F ||
        DecodeOgBasis(0x7FFF) != 131008.0F || std::bit_cast<std::uint32_t>(DecodeOgBasis(0x8000)) != 0x80000000u) {
        return false;
    }
    std::array<float,27> oracle{};
    oracle.fill(1.0F);
    // 4 skipped, 4 retained, one tail; signed 16-bit components.
    std::array<std::uint8_t,32> payload{};
    for (std::size_t i=0; i<30; i+=2) { payload[i]=2; }
    payload[0]=0xFE; payload[1]=0xFF;
    payload[30]=0xFF; payload[31]=1;
    if (!ApplyOgDiff(oracle,payload,9,5,2,0.5F,0.5F) ||
        oracle[11]!=1.0F || oracle[12]!=0.5F || oracle[13]!=1.5F || oracle[26]!=1.5F) { return false; }
    const auto once=oracle;
    if (!ApplyOgDiff(oracle,payload,9,5,2,0.5F,0.0F) || oracle!=once ||
        !ApplyOgDiff(oracle,payload,9,5,2,0.5F,0.5F) || oracle[12]!=0.0F) { return false; }
    oracle.fill(1.0F);
    if (!ApplyOgDiff(oracle,payload,9,5,2,0.5F,0.5F) || oracle!=once) { return false; }
    auto malformed=payload; malformed[31]=2;
    if (ApplyOgDiff(oracle,malformed,9,5,2,0.5F,0.5F) || oracle!=once ||
        ApplyOgDiff(oracle,payload,9,4,2,0.5F,0.5F)) { return false; }
    PackedDiff local{.modelVertices=9,.packedVertices=5,.runCount=2,.scale=0.5F,
        .bytes=std::vector<std::uint8_t>(payload.begin(),payload.end())};
    std::array<float,27> actualNative{}, ownedScratch{};
    actualNative.fill(1.0F);
    const auto owned = CompareOwnedCommit(actualNative,once,ownedScratch,local,0.5F);
    auto mismatch = once;
    mismatch[12] += 1.0F;
    if (owned.status != OwnedCommitStatus::Exact || owned.changedFloat != 15 ||
        owned.changedPacked != 15 || ownedScratch != once || actualNative[12] != 1.0F ||
        CompareOwnedCommit(actualNative,once,ownedScratch,local,0.0F).status != OwnedCommitStatus::InvalidDomain ||
        CompareOwnedCommit(actualNative,mismatch,ownedScratch,local,0.5F).status != OwnedCommitStatus::FloatMismatch) { return false; }
    if (CompareOwnedCommit(actualNative,once,actualNative,local,0.5F).status != OwnedCommitStatus::InvalidDomain ||
        CompareOwnedCommit(actualNative,actualNative,ownedScratch,local,0.5F).status != OwnedCommitStatus::InvalidDomain ||
        actualNative[12] != 1.0F) { return false; }
    mismatch[0] = std::numeric_limits<float>::quiet_NaN();
    if (CompareOwnedCommit(actualNative,mismatch,ownedScratch,local,0.5F).status != OwnedCommitStatus::InvalidDomain) { return false; }
    local.bytes.back()=2;
    if (CompareOwnedCommit(actualNative,once,ownedScratch,local,0.5F).status != OwnedCommitStatus::ArithmeticFailed) { return false; }
    if (ControlledWeight(0.0F) != 0.0F || ControlledWeight(-1.0F) != 0.0F ||
        ControlledWeight(1.01F) != 0.0F ||
        ControlledWeight(std::numeric_limits<float>::quiet_NaN()) != 0.0F ||
        ControlledWeight(1.0F) != kControlledGain) { return false; }
    for (float raw : {0.06F, 0.17F, 0.5F, 1.0F}) {
        const auto scaled = ControlledWeight(raw);
        if (!(scaled > 0.0F && scaled <= kControlledGain) ||
            std::abs(scaled - raw * 0.05F) > 1e-8F) { return false; }
    }
    ControlledCommitSession single;
    if (single.Select(false) || !single.Select(true) || single.Select(true) ||
        !single.Finish(true) || single.Select(true) || !single.Recover(true) || single.Select(true) ||
        single.State() != ControlledState::Recovered) { return false; }
    ControlledCommitSession failed;
    if (!failed.Select(true) || failed.Finish(false) || failed.Select(true) ||
        failed.State() != ControlledState::Failed) { return false; }
    ControlledCommitSession interrupted;
    if (!interrupted.Select(true)) { return false; }
    interrupted.Interrupt();
    if (interrupted.Finish(true) || interrupted.Select(true) ||
        interrupted.State() != ControlledState::Interrupted) { return false; }
    ControlledCommitSession repeated(true);
    if (repeated.Budget() != 16 || repeated.Selected() != 0 || repeated.Select(false)) { return false; }
    for (unsigned i = 0; i < kContinuousBudget; ++i) {
        if (!repeated.CanSelect() || !repeated.Select(true) || repeated.Select(true) ||
            !repeated.Finish(true) || repeated.Selected() != i + 1) { return false; }
    }
    if (repeated.CanSelect() || repeated.Select(true) || !repeated.Recover(true) ||
        repeated.State() != ControlledState::Recovered || repeated.Select(true)) { return false; }
    ControlledCommitSession early(true);
    if (!early.Select(true) || !early.Finish(true) || !early.Recover(true) || early.Select(true)) { return false; }
    ControlledCommitSession repeatFail(true);
    if (!repeatFail.Select(true) || !repeatFail.Finish(true) || !repeatFail.Select(true) ||
        repeatFail.Finish(false) || repeatFail.Select(true) || repeatFail.Recover(true)) { return false; }
    ControlledCommitSession repeatGap(true);
    if (!repeatGap.Select(true) || !repeatGap.Finish(true)) { return false; }
    repeatGap.Interrupt();
    if (repeatGap.CanSelect() || repeatGap.Recover(true) || repeatGap.State() != ControlledState::Interrupted) { return false; }
    ControlledCommitSession persistent(true,true);
    if (persistent.Budget() != 0 || persistent.Rearm(true)) { return false; }
    for (unsigned i = 0; i < 100; ++i) {
        if (!persistent.Select(true) || !persistent.Finish(true)) { return false; }
    }
    if (persistent.Selected() != 100 || !persistent.Recover(true) || persistent.CanSelect() ||
        persistent.Rearm(false) || !persistent.Rearm(true) || !persistent.Select(true) ||
        !persistent.Finish(true) || persistent.Selected() != 101) { return false; }
    persistent.Interrupt();
    if (persistent.Rearm(true) || persistent.CanSelect() ||
        ControlledWeight(1.0F,0.25F) != 0.25F || ControlledWeight(0.0F,0.25F) != 0.0F ||
        ControlledWeight(1.0F,0.26F) != 0.0F) { return false; }
    ResourceChain chain{.container=1,.extra=2,.holder=3,.link=4,.middle=5,.owner=6,
        .morphData=7,.nodeResource=8,.animation=9,.refs=2,.status=1};
    auto changedChain = chain;
    changedChain.refs = 3;
    if (!chain.SameIdentity(changedChain)) { return false; }
    changedChain.owner = 10;
    if (chain.SameIdentity(changedChain)) { return false; }
    changedChain = chain;
    changedChain.status = 4;
    if (chain.SameIdentity(changedChain)) { return false; }
    BindingObservation binding;
    ObservedBinding token{};
    token.tokens[0] = 123;
    if (binding.Observe(1,token,true,3) || binding.Observe(1,token,true,3) ||
        !binding.Observe(1,token,true,3) || binding.Serial()!=1 || binding.Stable()!=3 ||
        binding.Observe(2,token,true,3) || binding.Serial()!=2 || binding.Stable()!=1 ||
        binding.Observe(2,token,false,3) || binding.Stable()!=0 ||
        binding.Observe(2,token,true,3) || binding.Serial()!=3) { return false; }
    token.tokens[1] = 456;
    if (binding.Observe(2,token,true,3) || binding.Serial()!=4) { return false; }
    binding.Invalidate();
    if (binding.Stable()!=0 || binding.Observe(2,token,true,3) || binding.Serial()!=5) { return false; }
    constexpr std::uint8_t qualifiedFlags = 2 | 16 | 32;
    const auto window = SelectCpuIndexWindow(0x1000, 26208, 26368, 0x545AB00, 4368, qualifiedFlags, 256*1024);
    if (window.status != TopologyStatus::Exact || window.source != 0x1000 ||
        window.bytes != 26208 || window.width != 2 ||
        SelectCpuIndexWindow(0x1000, 26208, 26368, 0x545AB00, 4368, 2, 256*1024).status != TopologyStatus::OffsetUnqualified ||
        SelectCpuIndexWindow(0x1000, 26208, 26368, 0x545AB00, 4368, qualifiedFlags|8, 256*1024).status != TopologyStatus::PendingCopy ||
        SelectCpuIndexWindow(0x1000, 26208, 26368, 0x545AB00, 4368, qualifiedFlags|1, 256*1024).status != TopologyStatus::InvalidCpuData ||
        SelectCpuIndexWindow(0x1000, 26208, 26207, 0x545AB00, 4368, qualifiedFlags, 256*1024).status != TopologyStatus::InvalidSize ||
        SelectCpuIndexWindow(std::numeric_limits<std::uintptr_t>::max()-10, 26208, 26368, 0x545AB00, 4368, qualifiedFlags, 256*1024).status != TopologyStatus::InvalidSize ||
        SelectCpuIndexWindow(0x1000, 26208, 26368, 0x545AB01, 4368, qualifiedFlags, 256*1024).status != TopologyStatus::OffsetUnqualified) {
        return false;
    }
    const std::array<std::uint32_t, 6> expected{0,1,2, 0,2,3};
    std::array<std::uint64_t, 2> scratchA{}, scratchB{};
    const auto compare = [&](std::array<std::uint16_t, 6> indices) {
        std::array<std::uint8_t, 12> rawIndices{};
        std::memcpy(rawIndices.data(), indices.data(), rawIndices.size());
        return CompareTopology(expected, rawIndices, 2, 4, scratchA, scratchB);
    };
    if (compare({0,1,2,0,2,3}).status != TopologyStatus::Exact ||
        compare({2,3,0,1,2,0}).status != TopologyStatus::OrientedMultiset ||
        compare({0,2,1,0,2,3}).status != TopologyStatus::UnorientedMultiset ||
        compare({0,1,2,0,1,3}).status != TopologyStatus::ConnectivityDifferent ||
        compare({0,1,2,0,2,4}).status != TopologyStatus::InvalidIndex ||
        compare({0,2,1,0,2,3}).firstMismatch != 1 ||
        compare({0,1,2,0,1,2}).status != TopologyStatus::ConnectivityDifferent) {
        return false;
    }
    std::array<std::uint8_t, 24> wide{};
    std::memcpy(wide.data(), expected.data(), wide.size());
    const auto wideResult = CompareTopology(expected, wide, 4, 4, scratchA, scratchB);
    if (wideResult.status != TopologyStatus::Exact ||
        wideResult.actualHash != compare({0,1,2,0,2,3}).actualHash ||
        CompareTopology(expected, std::span(wide).first(23), 4, 4, scratchA, scratchB).status != TopologyStatus::DomainMismatch ||
        CompareTopology(expected, wide, 4, 4, {}, scratchB).status != TopologyStatus::Limit) {
        return false;
    }
    const auto bytes = BuildTri();
    TriResource resource;
    std::string reason;
    const bool parsed = ParseTriResource(bytes, resource, reason);
    if (!parsed || resource.triangleIndices.size() != 12 || resource.triangleIndices[2] != 2) { return false; }
    auto badTri = bytes;
    badTri[0x40 + 4 * 12] = 4;
    TriResource invalid;
    if (ParseTriResource(badTri, invalid, reason)) { return false; }
    if (!parsed ||
        resource.vertexCount != 4 || resource.triangleCount != 4 ||
        resource.records.size() != 1 || resource.Find("JawOpen") == nullptr ||
        resource.Find("FERF_Test_Mouth_Open") != nullptr ||
        resource.records[0].delta.size() != 24) {
        return false;
    }

    std::array<std::uintptr_t, kNativeChannelCount> native{};
    std::array<float, kNativeChannelCount> weights{};
    for (std::size_t index = 0; index < native.size(); ++index) {
        native[index] = 0x1000 + index;
        weights[index] = 0.25F;
    }
    RetargetPlan plan;
    if (BuildAdditivePlan({}, {}, 0x9000, 0.5F, plan) != RetargetPlanError::None ||
        plan.count != 1 || !plan.records[0].proxy ||
        BuildAdditivePlan(std::span(native).first(54), std::span(weights).first(54),
            0x9000, 0.5F, plan) != RetargetPlanError::None ||
        plan.count != 55 || plan.records[54].recordAddress != 0x9000 ||
        !plan.records[54].proxy) {
        return false;
    }
    for (std::size_t index = 0; index < 54; ++index) {
        if (plan.records[index].recordAddress != native[index] ||
            plan.records[index].weight != weights[index] || plan.records[index].proxy) {
            return false;
        }
    }
    if (BuildAdditivePlan(std::span(native).first(1), std::span(weights).first(1),
            0, 0.5F, plan) != RetargetPlanError::ProxyRecord ||
        BuildAdditivePlan(std::span(native).first(1), std::span(weights).first(1),
            0x9000, std::numeric_limits<float>::infinity(), plan) != RetargetPlanError::InvalidWeight) {
        return false;
    }

    Graph graph;
    if (!graph.AddMapping({.sourceChannel = 2, .targetMorph = "FERF_Test_Mouth_Open"})) {
        return false;
    }
    std::array<float, kNativeChannelCount> source{};
    std::array<bool, kNativeChannelCount> present{};
    source[2] = 0.75F;
    present[2] = true;
    const auto positive = EvaluateSingleSource(graph, 2, source, present);
    if (positive.state != ProxyInputState::Positive ||
        std::fabs(positive.weight - 0.75F) > 1e-6F) {
        return false;
    }
    present[2] = false;
    if (EvaluateSingleSource(graph, 2, source, present).state != ProxyInputState::Omitted) {
        return false;
    }
    present[2] = true;
    source[2] = 0.0F;
    if (EvaluateSingleSource(graph, 2, source, present).state != ProxyInputState::ExplicitZero) {
        return false;
    }
    return true;
}
