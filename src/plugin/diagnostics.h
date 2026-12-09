#pragma once

#include "runtime_gate.h"

#include <atomic>
#include <cstdint>
#include <string>

namespace ferf::diagnostics
{
    struct Config
    {
        bool enableDispatcherHook = false;
        std::uint32_t sampleEvery = 60;
    };

    [[nodiscard]] Config LoadConfig();

    struct DispatchStats
    {
        std::atomic<std::uint64_t> calls{ 0 };
        std::atomic<std::uint32_t> minCount{ UINT32_MAX };
        std::atomic<std::uint32_t> maxCount{ 0 };
        std::atomic<std::uint32_t> lastCount{ 0 };
    };

    [[nodiscard]] const DispatchStats& GetDispatchStats() noexcept;
    [[nodiscard]] bool InstallDispatcherHooks(
        const runtime::Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason);
    void LogDispatchSummary(std::string_view a_context);
    void RegisterMessageListener();
}
