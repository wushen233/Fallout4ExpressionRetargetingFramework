#pragma once

#include "runtime_gate.h"

#include <atomic>
#include <cstdint>
#include <span>
#include <string>

namespace ferf::diagnostics
{
    struct Config
    {
        bool enableDispatcherHook = false;
        bool enableResetObserver = false;
    };

    [[nodiscard]] Config LoadConfig();

    struct DispatchStats
    {
        std::atomic<std::uint64_t> calls{ 0 };
        std::atomic<std::uint32_t> minCount{ UINT32_MAX };
        std::atomic<std::uint32_t> maxCount{ 0 };
        std::atomic<std::uint32_t> lastCount{ 0 };
    };

    enum class EventKind : std::uint8_t
    {
        ResetCall1,
        ResetCall2,
        ResetCommitNormal,
        ResetCommitFeature,
        HeadBatchDispatch,
        MorphDispatch
    };

    struct DiagnosticEvent
    {
        std::uint64_t sequence = 0;
        EventKind kind = EventKind::ResetCall1;
        std::uint32_t threadId = 0;
        std::uintptr_t geometry = 0;
        std::uintptr_t base = 0;
        std::uintptr_t dynamic = 0;
        std::uint32_t vertexCount = 0;
        std::uint64_t beforeDynamicHash = 0;
        std::uint64_t afterDynamicHash = 0;
        std::uint64_t baseHash = 0;
        std::uint32_t count = 0;
    };

    [[nodiscard]] const DispatchStats& GetDispatchStats() noexcept;
    [[nodiscard]] bool InstallDispatcherHooks(
        const runtime::Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason);
    [[nodiscard]] bool InstallResetObserver(
        const runtime::Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason);
    [[nodiscard]] std::size_t CopyEvents(std::span<DiagnosticEvent> a_output) noexcept;
    void LogDispatchSummary(std::string_view a_context);
    void RegisterMessageListener();
}
