#pragma once

#include <cstdint>
#include <array>
#include <locale>
#include <ostream>
#include <string_view>

namespace ferf::diagnostics
{
    enum class Stage { Eligibility, Mapping, Validation, Basis, Oracle, Composition, Owned, Commit, Verification, Inclusive, Count };
    inline constexpr std::array stageNames{"eligibility", "mapping", "validation", "basis", "oracle",
        "composition", "owned", "commit", "verification", "inclusive"};
    static_assert(stageNames.size() == static_cast<unsigned>(Stage::Count));
    struct Timing
    {
        std::uint64_t count = 0, total = 0, maximum = 0;
        std::array<std::uint64_t, 8> buckets{};
    };
    struct RetargetManifestSnapshot
    {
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
