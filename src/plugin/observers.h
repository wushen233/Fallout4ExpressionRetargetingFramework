#pragma once

#include "ferf/diagnostic_capture.h"
#include "ferf/hook_installer.h"
#include "ferf/observer_abi.h"
#include "runtime_gate.h"

#include <string>

namespace ferf::diagnostics
{
    void SetEvaluatorBackend(runtime::EvaluatorBackend backend) noexcept;
    void ConfigureNativeSnapshots(bool enabled) noexcept;
    [[nodiscard]] Capture& GetCapture() noexcept;
    void InstallObserverPointers(
        std::uintptr_t a_moduleBase,
        const runtime::Profile& a_profile) noexcept;
    [[nodiscard]] std::vector<hook::CallSiteSpec> ObserverSites(
        std::uintptr_t a_moduleBase,
        const runtime::Profile& a_profile,
        bool a_includeDispatcher,
        bool a_includeReset,
        bool a_qualification,
        bool a_executor);
}
