#include "pch.h"

#include "diagnostics.h"

#include <algorithm>
#include <cctype>
#include <span>

namespace ferf::diagnostics
{
    namespace
    {
        constexpr std::string_view kConfigPath = "Data/F4SE/Plugins/FERF/FERF.ini";
        constexpr std::size_t kHookSize = 5;
        constexpr std::size_t kTrampolineSize = 14;
        constexpr std::size_t kEventCapacity = 256;

        struct HookSite
        {
            std::uintptr_t callSite = 0;
            std::uintptr_t trampoline = 0;
            std::array<std::uint8_t, kHookSize> original{};
            bool patched = false;
        };

        DispatchStats g_stats;
        HookSite g_batch;
        HookSite g_single;
        HookSite g_resetCall1;
        HookSite g_resetCall2;
        HookSite g_commitNormal;
        HookSite g_commitFeature;
        HookSite g_headBatch;
        std::atomic_bool g_installed{ false };
        std::atomic_bool g_eventCapture{ false };
        std::atomic<std::uint64_t> g_eventSequence{ 0 };
        std::array<DiagnosticEvent, kEventCapacity> g_events{};

        using ApplyMorphsFn = void (*)(void*, std::uint32_t, std::uint32_t*, float*, RE::BSTriShape*);
        using ResetHelperFn = void (*)(void*, void*);
        using CommitFn = void (*)(void*, const void*, bool);
        using HeadBatchFn = void (*)(void*, void*);
        ApplyMorphsFn g_applyMorphs = nullptr;
        ResetHelperFn g_resetHelperFn = nullptr;
        CommitFn g_commitNormalFn = nullptr;
        CommitFn g_commitFeatureFn = nullptr;
        HeadBatchFn g_headBatchFn = nullptr;

        struct GeometrySample
        {
            std::uintptr_t dynamic = 0;
            std::uint32_t vertexCount = 0;
            std::uint64_t hash = 0;
        };

        [[nodiscard]] bool IsReadable(std::uintptr_t a_address, std::size_t a_size)
        {
            if (a_address == 0) {
                return false;
            }
            MEMORY_BASIC_INFORMATION info{};
            if (VirtualQuery(reinterpret_cast<const void*>(a_address), &info, sizeof(info)) == 0) {
                return false;
            }
            if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
                return false;
            }
            const auto regionEnd =
                reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
            return a_address + a_size <= regionEnd;
        }

        [[nodiscard]] std::uint64_t HashBytes(const void* a_data, std::size_t a_size)
        {
            constexpr std::uint64_t kOffset = 0xCBF29CE484222325ULL;
            constexpr std::uint64_t kPrime = 0x100000001B3ULL;
            std::uint64_t hash = kOffset;
            const auto* bytes = static_cast<const std::uint8_t*>(a_data);
            for (std::size_t index = 0; index < a_size; ++index) {
                hash ^= bytes[index];
                hash *= kPrime;
            }
            return hash;
        }

        [[nodiscard]] GeometrySample SampleGeometry(
            const void* a_geometry,
            const void* a_base) noexcept
        {
            static_cast<void>(a_base);
            GeometrySample sample;
            const auto geometry = reinterpret_cast<std::uintptr_t>(a_geometry);
            if (!IsReadable(geometry, 0x188)) {
                return sample;
            }
            std::memcpy(&sample.vertexCount, reinterpret_cast<const void*>(geometry + 0x164), sizeof(std::uint16_t));
            std::memcpy(&sample.dynamic, reinterpret_cast<const void*>(geometry + 0x180), sizeof(std::uintptr_t));
            if (sample.dynamic != 0 && IsReadable(sample.dynamic, 64)) {
                sample.hash = HashBytes(reinterpret_cast<const void*>(sample.dynamic), 64);
            }
            return sample;
        }

        void PushEvent(
            EventKind a_kind,
            std::uintptr_t a_geometry,
            std::uintptr_t a_base,
            const GeometrySample& a_before,
            const GeometrySample& a_after,
            std::uint32_t a_count = 0) noexcept
        {
            if (!g_eventCapture.load(std::memory_order_relaxed)) {
                return;
            }
            const auto sequence = g_eventSequence.fetch_add(1, std::memory_order_relaxed) + 1;
            auto& event = g_events[(sequence - 1) % kEventCapacity];
            event = DiagnosticEvent{
                sequence,
                a_kind,
                GetCurrentThreadId(),
                a_geometry,
                a_base,
                a_after.dynamic != 0 ? a_after.dynamic : a_before.dynamic,
                a_after.vertexCount != 0 ? a_after.vertexCount : a_before.vertexCount,
                a_before.hash,
                a_after.hash,
                a_base != 0 && IsReadable(a_base, 64) ? HashBytes(reinterpret_cast<const void*>(a_base), 64) : 0,
                a_count
            };
        }

        [[nodiscard]] std::string Trim(std::string a_value)
        {
            const auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
            while (!a_value.empty() && isSpace(static_cast<unsigned char>(a_value.front()))) {
                a_value.erase(a_value.begin());
            }
            while (!a_value.empty() && isSpace(static_cast<unsigned char>(a_value.back()))) {
                a_value.pop_back();
            }
            return a_value;
        }

        [[nodiscard]] bool ParseBool(std::string a_value)
        {
            std::ranges::transform(a_value, a_value.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return a_value == "1" || a_value == "true" || a_value == "yes" || a_value == "on";
        }

        [[nodiscard]] bool AllocateNear(
            std::uintptr_t a_target,
            std::uintptr_t& a_trampoline,
            std::string& a_reason)
        {
            SYSTEM_INFO info{};
            GetSystemInfo(&info);
            const auto granularity = static_cast<std::uintptr_t>(info.dwAllocationGranularity);
            const auto base = a_target & ~(granularity - 1);
            constexpr std::uintptr_t kMaxDistance = 0x7FFF0000;

            for (std::uintptr_t delta = 0x10000000; delta <= 0x70000000; delta += 0x10000000) {
                for (const auto direction : { 1, -1 }) {
                    const auto candidate = direction > 0
                        ? base + delta
                        : (base > delta ? base - delta : 0);
                    if (candidate == 0) {
                        continue;
                    }
                    const auto aligned = candidate & ~(granularity - 1);
                    auto* memory = static_cast<std::uint8_t*>(VirtualAlloc(
                        reinterpret_cast<void*>(aligned),
                        kTrampolineSize,
                        MEM_RESERVE | MEM_COMMIT,
                        PAGE_EXECUTE_READWRITE));
                    if (!memory) {
                        continue;
                    }
                    const auto address = reinterpret_cast<std::uintptr_t>(memory);
                    const auto distance = address > a_target ? address - a_target : a_target - address;
                    if (distance <= kMaxDistance) {
                        a_trampoline = address;
                        return true;
                    }
                    VirtualFree(memory, 0, MEM_RELEASE);
                }
            }
            a_reason = "no executable trampoline allocation within rel32 range";
            return false;
        }

        [[nodiscard]] bool WriteTrampoline(std::uintptr_t a_trampoline, void* a_detour, std::string& a_reason)
        {
            std::array<std::uint8_t, kTrampolineSize> code{};
            code[0] = 0xFF;
            code[1] = 0x25;
            code[2] = 0x00;
            code[3] = 0x00;
            code[4] = 0x00;
            code[5] = 0x00;
            const auto target = reinterpret_cast<std::uint64_t>(a_detour);
            std::memcpy(code.data() + 6, &target, sizeof(target));
            std::memcpy(reinterpret_cast<void*>(a_trampoline), code.data(), code.size());
            FlushInstructionCache(
                GetCurrentProcess(),
                reinterpret_cast<const void*>(a_trampoline),
                code.size());
            if (std::memcmp(reinterpret_cast<const void*>(a_trampoline), code.data(), code.size()) != 0) {
                a_reason = "trampoline write verification failed";
                return false;
            }
            DWORD oldProtect = 0;
            if (!VirtualProtect(
                    reinterpret_cast<void*>(a_trampoline),
                    kTrampolineSize,
                    PAGE_EXECUTE_READ,
                    &oldProtect)) {
                a_reason = "trampoline could not be made read-execute";
                return false;
            }
            return true;
        }

        [[nodiscard]] bool RestoreCall(HookSite& a_site);

        [[nodiscard]] bool PatchCall(
            std::uintptr_t a_callSite,
            std::uintptr_t a_trampoline,
            std::uintptr_t a_expectedTarget,
            HookSite& a_site,
            std::string& a_reason)
        {
            std::memcpy(a_site.original.data(), reinterpret_cast<const void*>(a_callSite), kHookSize);
            if (a_site.original[0] != 0xE8) {
                a_reason = "CALL site no longer starts with E8";
                return false;
            }
            std::int32_t originalDisplacement = 0;
            std::memcpy(&originalDisplacement, a_site.original.data() + 1, sizeof(originalDisplacement));
            const auto originalTarget =
                a_callSite + kHookSize + static_cast<std::intptr_t>(originalDisplacement);
            if (originalTarget != a_expectedTarget) {
                a_reason = "CALL target changed after image verification";
                return false;
            }

            const auto displacement =
                static_cast<std::int64_t>(a_trampoline) -
                static_cast<std::int64_t>(a_callSite + kHookSize);
            if (displacement < std::numeric_limits<std::int32_t>::min() ||
                displacement > std::numeric_limits<std::int32_t>::max()) {
                a_reason = "trampoline is outside rel32 range";
                return false;
            }

            std::array<std::uint8_t, kHookSize> patch{};
            patch[0] = 0xE8;
            const auto rel = static_cast<std::int32_t>(displacement);
            std::memcpy(patch.data() + 1, &rel, sizeof(rel));

            a_site.callSite = a_callSite;
            a_site.trampoline = a_trampoline;

            DWORD oldProtect = 0;
            if (!VirtualProtect(
                    reinterpret_cast<void*>(a_callSite),
                    kHookSize,
                    PAGE_EXECUTE_READWRITE,
                    &oldProtect)) {
                a_reason = "VirtualProtect failed for CALL site";
                return false;
            }
            std::memcpy(reinterpret_cast<void*>(a_callSite), patch.data(), patch.size());
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(a_callSite), kHookSize);
            a_site.patched = true;
            const auto patched =
                std::memcmp(reinterpret_cast<const void*>(a_callSite), patch.data(), patch.size()) == 0;
            DWORD ignored = 0;
            VirtualProtect(reinterpret_cast<void*>(a_callSite), kHookSize, oldProtect, &ignored);
            if (!patched) {
                a_reason = "CALL patch verification failed";
                if (!RestoreCall(a_site)) {
                    a_reason += "; failed to restore the CALL site";
                }
                return false;
            }
            return true;
        }

        [[nodiscard]] bool RestoreCall(HookSite& a_site)
        {
            if (!a_site.patched) {
                return true;
            }
            DWORD oldProtect = 0;
            if (!VirtualProtect(
                    reinterpret_cast<void*>(a_site.callSite),
                    kHookSize,
                    PAGE_EXECUTE_READWRITE,
                    &oldProtect)) {
                return false;
            }
            std::memcpy(
                reinterpret_cast<void*>(a_site.callSite),
                a_site.original.data(),
                a_site.original.size());
            FlushInstructionCache(
                GetCurrentProcess(),
                reinterpret_cast<const void*>(a_site.callSite),
                kHookSize);
            const auto restored =
                std::memcmp(
                    reinterpret_cast<const void*>(a_site.callSite),
                    a_site.original.data(),
                    a_site.original.size()) == 0;
            DWORD ignored = 0;
            if (!VirtualProtect(
                    reinterpret_cast<void*>(a_site.callSite),
                    kHookSize,
                    oldProtect,
                    &ignored)) {
                // The instruction bytes are restored; use a safe executable
                // fallback if the original protection cannot be re-applied.
                VirtualProtect(
                    reinterpret_cast<void*>(a_site.callSite),
                    kHookSize,
                    PAGE_EXECUTE_READ,
                    &ignored);
            }
            a_site.patched = !restored;
            return restored;
        }

        [[nodiscard]] bool InstallCallHook(
            std::uintptr_t a_moduleBase,
            std::uint32_t a_callRva,
            std::uint32_t a_targetRva,
            void* a_detour,
            HookSite& a_site,
            std::string& a_reason)
        {
            std::uintptr_t trampoline = 0;
            const auto callSite = a_moduleBase + a_callRva;
            if (!AllocateNear(callSite, trampoline, a_reason) ||
                !WriteTrampoline(trampoline, a_detour, a_reason)) {
                if (trampoline != 0) {
                    VirtualFree(reinterpret_cast<void*>(trampoline), 0, MEM_RELEASE);
                }
                return false;
            }
            a_site.trampoline = trampoline;
            if (!PatchCall(
                    callSite,
                    trampoline,
                    a_moduleBase + a_targetRva,
                    a_site,
                    a_reason)) {
                if (!a_site.patched) {
                    VirtualFree(reinterpret_cast<void*>(trampoline), 0, MEM_RELEASE);
                    a_site.trampoline = 0;
                }
                return false;
            }
            return true;
        }

        void RollbackSites(
            std::span<HookSite* const> a_sites,
            std::string& a_reason) noexcept
        {
            for (auto* site : a_sites) {
                if (!site) {
                    continue;
                }
                if (site->patched && !RestoreCall(*site)) {
                    a_reason += "; one CALL site remains patched";
                    continue;
                }
                if (!site->patched && site->trampoline != 0) {
                    VirtualFree(reinterpret_cast<void*>(site->trampoline), 0, MEM_RELEASE);
                    site->trampoline = 0;
                }
            }
        }

        void OnDispatch(
            void* a_morphData,
            std::uint32_t a_count,
            std::uint32_t* a_indices,
            float* a_weights,
            RE::BSTriShape* a_geometry) noexcept
        {
            g_stats.calls.fetch_add(1, std::memory_order_relaxed);
            g_stats.lastCount.store(a_count, std::memory_order_relaxed);
            auto minimum = g_stats.minCount.load(std::memory_order_relaxed);
            while (a_count < minimum &&
                   !g_stats.minCount.compare_exchange_weak(
                       minimum,
                       a_count,
                       std::memory_order_relaxed)) {
            }
            auto maximum = g_stats.maxCount.load(std::memory_order_relaxed);
            while (a_count > maximum &&
                   !g_stats.maxCount.compare_exchange_weak(
                       maximum,
                       a_count,
                       std::memory_order_relaxed)) {
            }

            if (g_applyMorphs) {
                const auto before = SampleGeometry(a_geometry, nullptr);
                g_applyMorphs(a_morphData, a_count, a_indices, a_weights, a_geometry);
                const auto after = SampleGeometry(a_geometry, nullptr);
                PushEvent(
                    EventKind::MorphDispatch,
                    reinterpret_cast<std::uintptr_t>(a_geometry),
                    0,
                    before,
                    after,
                    a_count);
            }
        }

        void ObserveResetCall(
            EventKind a_kind,
            void* a_manager,
            void* a_geometry) noexcept
        {
            if (!g_resetHelperFn) {
                return;
            }
            const auto before = SampleGeometry(a_geometry, nullptr);
            g_resetHelperFn(a_manager, a_geometry);
            const auto after = SampleGeometry(a_geometry, nullptr);
            PushEvent(
                a_kind,
                reinterpret_cast<std::uintptr_t>(a_geometry),
                0,
                before,
                after);
        }

        void OnResetCall1(void* a_manager, void* a_geometry) noexcept
        {
            ObserveResetCall(EventKind::ResetCall1, a_manager, a_geometry);
        }

        void OnResetCall2(void* a_manager, void* a_geometry) noexcept
        {
            ObserveResetCall(EventKind::ResetCall2, a_manager, a_geometry);
        }

        void ObserveResetCommit(
            EventKind a_kind,
            void* a_geometry,
            const void* a_base,
            bool a_auxiliary,
            CommitFn a_commit) noexcept
        {
            if (!a_commit) {
                return;
            }
            const auto before = SampleGeometry(a_geometry, a_base);
            a_commit(a_geometry, a_base, a_auxiliary);
            const auto after = SampleGeometry(a_geometry, a_base);
            PushEvent(
                a_kind,
                reinterpret_cast<std::uintptr_t>(a_geometry),
                reinterpret_cast<std::uintptr_t>(a_base),
                before,
                after);
        }

        void OnResetCommitNormal(void* a_geometry, const void* a_base, bool a_auxiliary) noexcept
        {
            ObserveResetCommit(
                EventKind::ResetCommitNormal,
                a_geometry,
                a_base,
                a_auxiliary,
                g_commitNormalFn);
        }

        void OnResetCommitFeature(void* a_geometry, const void* a_base, bool a_auxiliary) noexcept
        {
            ObserveResetCommit(
                EventKind::ResetCommitFeature,
                a_geometry,
                a_base,
                a_auxiliary,
                g_commitFeatureFn);
        }

        void OnHeadBatch(void* a_node, void* a_morphData) noexcept
        {
            const void* geometry = nullptr;
            if (a_morphData && IsReadable(reinterpret_cast<std::uintptr_t>(a_morphData), sizeof(void*))) {
                std::memcpy(&geometry, a_morphData, sizeof(void*));
            }
            const auto before = SampleGeometry(geometry, nullptr);
            if (g_headBatchFn) {
                g_headBatchFn(a_node, a_morphData);
            }
            const auto after = SampleGeometry(geometry, nullptr);
            PushEvent(
                EventKind::HeadBatchDispatch,
                reinterpret_cast<std::uintptr_t>(geometry),
                0,
                before,
                after);
        }

        void OnF4SEMessage(F4SE::MessagingInterface::Message* a_message)
        {
            if (!a_message) {
                return;
            }
            if (a_message->type == F4SE::MessagingInterface::kPostLoadGame) {
                LogDispatchSummary("post-load-game");
            }
        }
    }

    Config LoadConfig()
    {
        Config config;
        std::ifstream input{ std::filesystem::path(kConfigPath) };
        if (!input) {
            return config;
        }

        std::string section;
        std::string line;
        while (std::getline(input, line)) {
            line = Trim(line);
            if (line.empty() || line.front() == ';' || line.front() == '#') {
                continue;
            }
            if (line.front() == '[' && line.back() == ']') {
                section = line.substr(1, line.size() - 2);
                continue;
            }
            const auto separator = line.find('=');
            if (separator == std::string::npos) {
                continue;
            }
            const auto key = Trim(line.substr(0, separator));
            const auto value = Trim(line.substr(separator + 1));
            if (section == "Diagnostics" && key == "EnableDispatcherHook") {
                config.enableDispatcherHook = ParseBool(value);
            } else if (section == "Diagnostics" && key == "EnableResetObserver") {
                config.enableResetObserver = ParseBool(value);
            }
        }
        return config;
    }

    const DispatchStats& GetDispatchStats() noexcept
    {
        return g_stats;
    }

    bool InstallDispatcherHooks(
        const runtime::Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason)
    {
        if (a_profile.kind == runtime::Kind::Unsupported) {
            a_reason = "unsupported runtime";
            return false;
        }

        g_applyMorphs = reinterpret_cast<ApplyMorphsFn>(a_moduleBase + a_profile.applyMorphsRva);
        // F4SE loads plugins before the render loop. The sites are re-read and
        // byte-verified immediately before each write; threads are not
        // suspended, so this remains a plugin-load-time operation.
        if (!InstallCallHook(
                a_moduleBase,
                a_profile.batchCallRva,
                a_profile.applyMorphsRva,
                reinterpret_cast<void*>(&OnDispatch),
                g_batch,
                a_reason)) {
            return false;
        }
        if (!InstallCallHook(
                a_moduleBase,
                a_profile.singleCallRva,
                a_profile.applyMorphsRva,
                reinterpret_cast<void*>(&OnDispatch),
                g_single,
                a_reason)) {
            std::array<HookSite*, 1> sites{ &g_batch };
            RollbackSites(sites, a_reason);
            return false;
        }
        g_installed.store(true, std::memory_order_release);
        return true;
    }

    bool InstallResetObserver(
        const runtime::Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason)
    {
        if (a_profile.kind == runtime::Kind::Unsupported) {
            a_reason = "unsupported runtime";
            return false;
        }

        g_resetHelperFn = reinterpret_cast<ResetHelperFn>(a_moduleBase + a_profile.resetHelperRva);
        g_commitNormalFn = reinterpret_cast<CommitFn>(a_moduleBase + a_profile.normalCommitRva);
        g_commitFeatureFn = reinterpret_cast<CommitFn>(a_moduleBase + a_profile.featureCommitRva);
        g_headBatchFn = reinterpret_cast<HeadBatchFn>(a_moduleBase + a_profile.headBatchWrapperRva);

        if (!InstallCallHook(
                a_moduleBase,
                a_profile.resetCall1Rva,
                a_profile.resetHelperRva,
                reinterpret_cast<void*>(&OnResetCall1),
                g_resetCall1,
                a_reason)) {
            return false;
        }
        if (!InstallCallHook(
                a_moduleBase,
                a_profile.resetCall2Rva,
                a_profile.resetHelperRva,
                reinterpret_cast<void*>(&OnResetCall2),
                g_resetCall2,
                a_reason)) {
            std::array<HookSite*, 1> sites{ &g_resetCall1 };
            RollbackSites(sites, a_reason);
            return false;
        }
        if (!InstallCallHook(
                a_moduleBase,
                a_profile.normalCommitCallRva,
                a_profile.normalCommitRva,
                reinterpret_cast<void*>(&OnResetCommitNormal),
                g_commitNormal,
                a_reason)) {
            std::array<HookSite*, 2> sites{ &g_resetCall1, &g_resetCall2 };
            RollbackSites(sites, a_reason);
            return false;
        }
        if (!InstallCallHook(
                a_moduleBase,
                a_profile.featureCommitCallRva,
                a_profile.featureCommitRva,
                reinterpret_cast<void*>(&OnResetCommitFeature),
                g_commitFeature,
                a_reason)) {
            std::array<HookSite*, 3> sites{ &g_resetCall1, &g_resetCall2, &g_commitNormal };
            RollbackSites(sites, a_reason);
            return false;
        }
        if (!InstallCallHook(
                a_moduleBase,
                a_profile.headBatchCallRva,
                a_profile.headBatchWrapperRva,
                reinterpret_cast<void*>(&OnHeadBatch),
                g_headBatch,
                a_reason)) {
            std::array<HookSite*, 4> sites{
                &g_resetCall1,
                &g_resetCall2,
                &g_commitNormal,
                &g_commitFeature
            };
            RollbackSites(sites, a_reason);
            return false;
        }
        g_eventCapture.store(true, std::memory_order_release);
        return true;
    }

    std::size_t CopyEvents(std::span<DiagnosticEvent> a_output) noexcept
    {
        const auto sequence = g_eventSequence.load(std::memory_order_acquire);
        const auto count = std::min<std::uint64_t>(sequence, kEventCapacity);
        const auto first = sequence - count;
        const auto copied = std::min<std::size_t>(a_output.size(), static_cast<std::size_t>(count));
        for (std::size_t index = 0; index < copied; ++index) {
            a_output[index] = g_events[(first + index) % kEventCapacity];
        }
        return copied;
    }

    void LogDispatchSummary(std::string_view a_context)
    {
        if (!g_installed.load(std::memory_order_acquire)) {
            return;
        }
        const auto minimum = g_stats.minCount.load(std::memory_order_relaxed);
        REX::INFO(
            "[FERF] dispatcher summary context={} calls={} countRange=({},{}) lastCount={}",
            a_context,
            g_stats.calls.load(std::memory_order_relaxed),
            minimum == UINT32_MAX ? 0 : minimum,
            g_stats.maxCount.load(std::memory_order_relaxed),
            g_stats.lastCount.load(std::memory_order_relaxed));
    }

    void RegisterMessageListener()
    {
        if (auto* messaging = F4SE::GetMessagingInterface()) {
            messaging->RegisterListener(&OnF4SEMessage);
        }
    }
}
