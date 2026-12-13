#pragma once

#include "runtime_gate.h"
#include "ferf/replacement.h"
#include "ferf/expression_profile.h"
#include "ferf/diagnostic_capture.h"
#include "ferf/retarget_manifest.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>

namespace ferf::retarget
{
    using EvaluatorFn = void (*)(std::uint32_t, const void*, const void*, const float*, void*);

    struct Config
    {
        std::string measurement = "Legacy";
        ExpressionProfile profile;
        bool enabled = false;
        std::uint64_t fingerprint{};
        bool selective = false;
        Policies policies{};
        std::uint64_t topology{}, neutral{};
        bool strict = false;
        bool write = false;
        bool controlledCommit = false;
        bool continuousCommit = false;
        bool persistentCommit = false;
        unsigned persistentGainPercent = 5;
        bool discovery = false;
        bool requireReset = true;
        std::uint32_t targetActorFormId = 0;
        std::string targetShapeName;
        std::string proxyTriPath;
        std::string proxyTriSha256;
        std::string proxyRecordName = "FERF_Test_Mouth_Open";
        std::string sourceChannelName = "JawOpen";
        unsigned minimumStableUpdates = 3;
        bool valid = true;
        std::string reason;
    };

    struct Status
    {
        bool continuousObservation = false;
        bool configured = false;
        bool assetValid = false;
        bool shadowReady = false;
        bool writeEligible = false;
        bool controlledCommitArmed = false;
        bool continuousCommitArmed = false;
        bool persistentCommitArmed = false;
        std::string reason;
    };

    [[nodiscard]] Config LoadConfig() noexcept;
    [[nodiscard]] Status Configure(
        const Config& a_config,
        std::uintptr_t a_moduleBase,
        runtime::EvaluatorBackend a_backend) noexcept;

    void RecordNativeCommit(std::uint64_t ns) noexcept;
    bool NeedsRuntimeUpdate(void* node) noexcept;
    bool BeginUpdate(void* a_node, std::uint64_t captureEpoch, diagnostics::TraceEvent& witness) noexcept;
    void OnUnobservedUpdate(void* node) noexcept;
    void EndUpdate() noexcept;
    bool BeginPart(void* a_shape, diagnostics::TraceEvent& witness) noexcept;
    void EndPart(void* morphData) noexcept;
    void OnReset(void* a_shape) noexcept;
    void OnCommitBegin(void* a_geometry) noexcept;
    void OnCommitReturn(void* a_geometry) noexcept;
    void OnBasisWriter(
        unsigned a_axis,
        void* a_destination,
        std::size_t a_destinationStride,
        const void* a_source,
        std::size_t a_sourceStride,
        std::size_t a_count) noexcept;
    std::uint8_t OnDynamicCopy(void* a_source, void* a_destination, std::uint32_t a_count, std::uint32_t a_stride,
                               diagnostics::TraceEvent& witness) noexcept;

    void OnDecoded(void* destination, std::uint32_t count) noexcept;
    bool BeginNumericCommit(void* geometry, const void* xyz, std::uint8_t flag, bool feature,
                            diagnostics::TraceEvent& witness) noexcept;
    const void* SelectControlledCommit(void* geometry, const void* xyz) noexcept;
    void EndNumericCommit(void* geometry, diagnostics::TraceEvent& witness) noexcept;
    void BeginDispatch(
        void* a_morphData,
        std::uint32_t a_count,
        const std::uint32_t* a_indices,
        const float* a_weights,
        void* a_geometry) noexcept;
    void EndUntracedDispatch() noexcept;
    bool EndDispatch(diagnostics::TraceEvent& witness, diagnostics::TraceEvent& topology,
                     diagnostics::TraceEvent& comparison, std::array<diagnostics::TraceEvent, 11>& lifetime) noexcept;
    void InvalidateBinding(bool loadBlocked) noexcept;
    [[nodiscard]] bool TryEvaluator(
        std::uint32_t a_count,
        const void* a_records,
        const void* a_auxiliary,
        const float* a_weights,
        void* a_geometry,
        EvaluatorFn a_evaluator) noexcept;

    [[nodiscard]] const Status& GetStatus() noexcept;
    [[nodiscard]] bool WriteActive() noexcept;
    [[nodiscard]] diagnostics::RetargetManifestSnapshot ManifestSnapshot();
}
