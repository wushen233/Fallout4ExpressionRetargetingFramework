#pragma once

#include <cstdint>
#include <array>
#include <bit>
#include <atomic>
#include <cstddef>
#include <locale>
#include <ostream>
#include <string_view>

namespace ferf::diagnostics
{
    enum class Stage { Eligibility, Mapping, Validation, Basis, Oracle, Composition, Owned, Commit, Verification, Inclusive, Admission, Resource, Payload, Topology, Fingerprint, Reference, PreCommit, Witness, Count };
    inline constexpr std::array stageNames{"eligibility", "mapping", "validation", "basis", "oracle",
        "composition", "owned", "commit", "verification", "inclusive", "admission", "resource",
        "payload", "topology", "fingerprint", "reference", "preCommit", "witness"};
    static_assert(stageNames.size() == static_cast<unsigned>(Stage::Count));
    inline constexpr std::size_t kTimingBins = 14;
    constexpr std::size_t TimingBin(std::uint64_t ns) noexcept
    {
        const auto index = static_cast<std::size_t>(std::bit_width(ns / 1000));
        return index < kTimingBins ? index : kTimingBins - 1;
    }
    static_assert(TimingBin(999) == 0 && TimingBin(1000) == 1);
    static_assert(TimingBin(128000) == 8 && TimingBin(4095999) == 12);
    static_assert(TimingBin(4096000) == 13 && TimingBin(UINT64_MAX) < kTimingBins);

    struct Timing
    {
        std::uint64_t count = 0, total = 0, maximum = 0;
        std::array<std::uint64_t, kTimingBins> buckets{};
    };
    struct Counter
    {
        std::atomic<std::uint64_t> count{}, total{}, maximum{};
        std::array<std::atomic<std::uint64_t>, kTimingBins> buckets{};
        void Add(std::uint64_t ns) noexcept
        {
            constexpr auto order = std::memory_order_relaxed;
            count.fetch_add(1, order);
            total.fetch_add(ns, order);
            auto peak = maximum.load(order);
            while (peak < ns && !maximum.compare_exchange_weak(peak, ns, order)) {}
            const auto bin = TimingBin(ns);
            buckets[bin].fetch_add(1, order);
        }
        Timing Snapshot() const noexcept
        {
            Timing t{count.load(), total.load(), maximum.load(), {}};
            for (std::size_t i=0; i<buckets.size(); ++i) t.buckets[i] = buckets[i].load();
            return t;
        }
    };
    enum class BatchRejectReason { None, Warmup, MissingEvaluator, ZeroNative, InvalidInput, InvalidResource,
        RecordMismatch, LockMismatch, ThreadMismatch, LifecycleChange, TopologyMismatch, NumericalMismatch,
        CommitMismatch, UnsupportedRoute, StickyFailure, NoPackedChange, Count };
    inline constexpr std::array reasons{"none","warmup","missingEvaluator","zeroNative","invalidInput",
        "invalidResource","recordMismatch","lockMismatch","threadMismatch","lifecycleChange","topologyMismatch",
        "numericalMismatch","commitMismatch","unsupportedRoute","stickyFailure","noPackedChange"};
    static_assert(reasons.size() == static_cast<unsigned>(BatchRejectReason::Count));
    struct BatchWitness
    {
        std::uint64_t present{}, positive{}, native{}, production{}, reference{}, expected{}, actual{},
            resource{}, epoch{}, serial{}, active{}, floatMismatch{}, packedMismatch{}, sequence{};
        std::array<unsigned, 54> inputs{};
        std::array<unsigned, 64> weights{};
        unsigned route{}, status{};
        BatchRejectReason reason{};
    };
    struct ReplacementWitness
    {
        std::uint64_t replace{}, additive{}, preserved{}, replaced{}, filtered{}, candidatePacked{};
        unsigned count{}, retained{};
        BatchWitness batch{};
        unsigned targets{};
    };
    using SlotProof = std::array<std::uint64_t, 13>;
    struct ReplacementEvent
    {
        BatchWitness batch{};
        std::array<SlotProof, 54> slots{};
        std::uint64_t basis{}, filtered{}, nativePacked{}, candidatePacked{}, contributing{}, preserved{}, replaced{},
            replace{}, additive{}, fingerprint{}, pre{}, post{};
        unsigned count{}, thread{}, depth{}, gate{}, failure{}, targets{};
    };
    struct RetargetManifestSnapshot
    {
        std::array<ReplacementEvent, 8> events{};
        ReplacementWitness replacement{};
        std::array<BatchWitness, 4> history{};
        std::array<std::uint64_t, reasons.size()> rejects{};
        std::string_view mode = "Legacy";
        std::array<Timing, stageNames.size()> timing{};
        std::uint64_t batchExact = 0, batchFallback = 0, batchRejected = 0;
        bool configured = false;
        bool assetValid = false;
        bool shadowReady = false;
        bool stickyWriteDisabled = false;
        bool controlledCommitArmed = false;
        bool continuousCommitArmed = false;
        bool persistentCommitArmed = false;
        std::uint32_t persistentGainPercent = 5;
        std::uint64_t outsideCaptureApplied = 0, targetTimedUpdates = 0, targetUpdateTotalNs = 0, targetUpdateMaxNs = 0;
        std::uint32_t controlledBudget = 1, controlledSelected = 0;
        std::uint32_t controlledState = 0;
        std::uint64_t controlledPassed = 0, controlledFailed = 0, recoveryPassed = 0, recoveryFailed = 0;
        std::uint32_t stableUpdates = 0;
        std::uint64_t lifecycleEpoch = 0;
        std::uint64_t observationSerial = 0;
        bool loadBlocked = false;
        std::uint64_t numericAttempts = 0;
        std::uint64_t numericPassed = 0;
        std::uint64_t proxyShadowPrepared = 0;
        std::uint64_t proxyShadowFailed = 0;
        std::uint64_t ownedCommitAttempts = 0;
        std::uint64_t ownedCommitReady = 0;
        std::uint64_t builtShadowPlans = 0;
        std::uint64_t candidateShadowPlans = 0;
        std::uint64_t mergedExecutions = 0;
        std::uint64_t zeroNativeExecutions = 0;
        std::uint64_t rejectedPlans = 0;
        std::uint64_t lastRecordCount = 0;
        std::uint64_t lastProxyWeightBits = 0;
    };

    // Final root property and root close are serialized together. This exact
    // production path is also exercised by the C++ fixture exporter.
    inline void WriteRetargetManifestTail(std::ostream& out, const RetargetManifestSnapshot& s)
    {
        out.imbue(std::locale::classic());
        out << std::dec
            << "  \"retarget\": {\n"
            << "    \"batchRejectReasons\": {";
        for (std::size_t i = 1; i < reasons.size(); ++i)
            out << (i == 1 ? "" : ",") << '"' << reasons[i] << "\":" << s.rejects[i];
        out << "},\n";
        const auto& r = s.replacement;
        if (r.batch.sequence) {
            const auto& w = r.batch;
            out << "    \"replacementShadow\": {";
            const auto field = [&](const char* key, auto value) { out << '"' << key << "\":" << value << ','; };
            field("replace", r.replace); field("additive", r.additive);
            field("preserved", r.preserved); field("replaced", r.replaced);
            field("count", r.count); field("retained", r.retained);
            field("filtered", r.filtered); field("candidatePacked", r.candidatePacked);
            field("native", w.native); field("production", w.production); field("reference", w.reference);
            field("expected", w.expected); field("actual", w.actual); field("active", w.active);
            field("present", w.present); field("positive", w.positive);
            out << "\"reason\":\"" << reasons[static_cast<unsigned>(w.reason)] << "\",\"inputs\":[";
            for (unsigned i=0; i<w.inputs.size(); ++i) out << (i ? "," : "") << w.inputs[i];
            out << "],\"weights\":[";
            for (unsigned i=0; i<r.targets; ++i) out << (i ? "," : "") << w.weights[i];
            out << "]},\n";
        }
        out << "    \"replacementV2\":[";
        bool separator = false;
        for (const auto& v : s.events) {
            const auto& b = v.batch;
            if (!b.sequence) continue;
            if (separator) out << ',';
            separator = true;
            out << '{';
            const auto field = [&](const char* key, auto value) { out << '"' << key << "\":" << value << ','; };
            field("sequence", b.sequence); field("fingerprint", v.fingerprint);
            field("present", b.present); field("positive", b.positive); field("contributing", v.contributing);
            field("replace", v.replace); field("additive", v.additive);
            field("preserve", ((1ULL << 54)-1) & ~(v.replace | v.additive));
            field("preserved", v.preserved); field("replaced", v.replaced);
            field("count", v.count); field("retained", std::popcount(v.preserved));
            field("basis", v.basis); field("filtered", v.filtered); field("native", b.native);
            field("candidatePacked", v.candidatePacked); field("nativePacked", v.nativePacked);
            field("expected", b.expected); field("actual", b.actual); field("active", b.active);
            field("production", b.production); field("reference", b.reference);
            field("floatMismatch", b.floatMismatch); field("packedMismatch", b.packedMismatch);
            field("pre", v.pre); field("post", v.post); field("resource", b.resource);
            field("epoch", b.epoch); field("serial", b.serial); field("thread", v.thread);
            field("depth", v.depth); field("gate", v.gate); field("failure", v.failure); field("status", b.status);
            out << "\"reason\":\"" << reasons[static_cast<unsigned>(b.reason)] << "\",\"inputs\":[";
            for (unsigned i=0; i<b.inputs.size(); ++i) out << (i ? "," : "") << b.inputs[i];
            out << "],\"weights\":[";
            for (unsigned i=0; i<v.targets; ++i) out << (i ? "," : "") << b.weights[i];
            out << "],\"slots\":[";
            for (unsigned i=0; i<v.count; ++i) {
                out << (i ? ",[" : "[");
                for (unsigned j=0; j<v.slots[i].size(); ++j) out << (j ? "," : "") << v.slots[i][j];
                out << ']';
            }
            out << "]}";
        }
        out << "],\n";
        out << "    \"batchWitnesses\": [";
        bool first = true;
        for (const auto& b : s.history) {
            if (!b.sequence) continue;
            if (!first) out << ',';
            first = false;
            out << "{\"profile\":\"Shinano-R12-v1\",\"sequence\":" << b.sequence
                << ",\"present\":" << b.present << ",\"positive\":" << b.positive
                << ",\"active\":" << b.active << ",\"count\":" << ((b.active & 1) + (b.active >> 1))
                << ",\"weights\":[" << b.weights[0] << ',' << b.weights[1] << "],\"inputs\":[";
            for (unsigned i = 0; i < 54; ++i) out << (i ? "," : "") << b.inputs[i];
            out << "],\"native\":" << b.native << ",\"production\":" << b.production
                << ",\"reference\":" << b.reference << ",\"expected\":" << b.expected
                << ",\"actual\":" << b.actual << ",\"floatMismatch\":" << b.floatMismatch
                << ",\"packedMismatch\":" << b.packedMismatch << ",\"resource\":" << b.resource
                << ",\"epoch\":" << b.epoch << ",\"serial\":" << b.serial << ",\"route\":" << b.route
                << ",\"status\":" << b.status << ",\"reason\":\"" << reasons[static_cast<unsigned>(b.reason)] << "\"}";
        }
        out << "],\n"
            << "    \"measurement\": \"" << s.mode << "\",\n"
            << "    \"batchExact\": " << s.batchExact << ", \"batchFallback\": " << s.batchFallback
            << ", \"batchRejected\": " << s.batchRejected << ",\n    \"timingNs\": {";
        for (std::size_t i = 0; i < s.timing.size(); ++i) {
            const auto& t = s.timing[i];
            out << (i ? ", " : "") << '"' << stageNames[i] << "\": {\"count\":" << t.count
                << ",\"total\":" << t.total << ",\"max\":" << t.maximum << ",\"buckets\":[";
            for (std::size_t j = 0; j < t.buckets.size(); ++j) out << (j ? "," : "") << t.buckets[j];
            out << "]}";
        }
        out << "},\n"
            << "    \"configured\": " << (s.configured ? "true" : "false") << ",\n"
            << "    \"assetValid\": " << (s.assetValid ? "true" : "false") << ",\n"
            << "    \"shadowReady\": " << (s.shadowReady ? "true" : "false") << ",\n"
            << "    \"writeEligible\": false,\n"
            << "    \"stickyWriteDisabled\": " << (s.stickyWriteDisabled ? "true" : "false") << ",\n"
            << "    \"controlledCommitArmed\": " << (s.controlledCommitArmed ? "true" : "false") << ",\n"
            << "    \"continuousCommitArmed\": " << (s.continuousCommitArmed ? "true" : "false") << ",\n"
            << "    \"persistentCommitArmed\": " << (s.persistentCommitArmed ? "true" : "false") << ",\n"
            << "    \"persistentGainPercent\": " << s.persistentGainPercent << ",\n"
            << "    \"outsideCaptureApplied\": " << s.outsideCaptureApplied << ",\n"
            << "    \"targetTimedUpdates\": " << s.targetTimedUpdates << ",\n"
            << "    \"targetUpdateTotalNs\": " << s.targetUpdateTotalNs << ",\n"
            << "    \"targetUpdateMaxNs\": " << s.targetUpdateMaxNs << ",\n"
            << "    \"controlledBudget\": " << s.controlledBudget << ",\n"
            << "    \"controlledSelected\": " << s.controlledSelected << ",\n"
            << "    \"controlledState\": " << s.controlledState << ",\n"
            << "    \"controlledPassed\": " << s.controlledPassed << ",\n"
            << "    \"controlledFailed\": " << s.controlledFailed << ",\n"
            << "    \"recoveryPassed\": " << s.recoveryPassed << ",\n"
            << "    \"recoveryFailed\": " << s.recoveryFailed << ",\n"
            << "    \"stableUpdates\": " << s.stableUpdates << ",\n"
            << "    \"lifecycleEpoch\": " << s.lifecycleEpoch << ",\n"
            << "    \"observationSerial\": " << s.observationSerial << ",\n"
            << "    \"loadBlocked\": " << (s.loadBlocked ? "true" : "false") << ",\n"
            << "    \"qualifiedShadowPlans\": 0,\n"
            << "    \"numericAttempts\": " << s.numericAttempts << ",\n"
            << "    \"numericPassed\": " << s.numericPassed << ",\n"
            << "    \"proxyShadowPrepared\": " << s.proxyShadowPrepared << ",\n"
            << "    \"proxyShadowFailed\": " << s.proxyShadowFailed << ",\n"
            << "    \"ownedCommitAttempts\": " << s.ownedCommitAttempts << ",\n"
            << "    \"ownedCommitReady\": " << s.ownedCommitReady << ",\n"
            << "    \"builtShadowPlans\": " << s.builtShadowPlans << ",\n"
            << "    \"candidateShadowPlans\": " << s.candidateShadowPlans << ",\n"
            << "    \"mergedExecutions\": " << s.mergedExecutions << ",\n"
            << "    \"zeroNativeExecutions\": " << s.zeroNativeExecutions << ",\n"
            << "    \"rejectedPlans\": " << s.rejectedPlans << ",\n"
            << "    \"lastRecordCount\": " << s.lastRecordCount << ",\n"
            << "    \"lastProxyWeightBits\": " << s.lastProxyWeightBits << "\n"
            << "  }\n}\n";
    }
}
