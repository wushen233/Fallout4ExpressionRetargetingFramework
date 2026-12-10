#pragma once

#include "ferf/diagnostic_capture.h"
#include "runtime_gate.h"

#include <cstdint>

namespace ferf::diagnostics
{
    struct Config
    {
        bool enableDispatcherHook = false;
        bool enableResetObserver = false;
        bool enableCapture = false;
        bool captureWeights = false;
        bool captureOnLoad = true;
    };

    [[nodiscard]] Config LoadConfig();
    [[nodiscard]] bool InstallObservers(
        const runtime::Profile& a_profile,
        std::uintptr_t a_moduleBase,
        const Config& a_config,
        std::string& a_reason);
    void RegisterMessageListener(const Config& a_config);
    [[nodiscard]] bool ExportTrace();
}
