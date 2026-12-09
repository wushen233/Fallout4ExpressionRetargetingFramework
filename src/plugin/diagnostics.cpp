#include "pch.h"

#include "diagnostics.h"

#include <algorithm>
#include <cctype>

namespace ferf::diagnostics
{
    namespace
    {
        constexpr std::string_view kConfigPath = "Data/F4SE/Plugins/FERF/FERF.ini";
        constexpr std::size_t kHookSize = 5;
        constexpr std::size_t kTrampolineSize = 14;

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
        std::atomic_bool g_installed{ false };

        using ApplyMorphsFn = void (*)(void*, std::uint32_t, std::uint32_t*, float*, RE::BSTriShape*);
        ApplyMorphsFn g_applyMorphs = nullptr;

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
                g_applyMorphs(a_morphData, a_count, a_indices, a_weights, a_geometry);
            }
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

        // F4SE loads plugins before the render loop. The sites are re-read and
        // byte-verified immediately before each write; threads are not
        // suspended, so this remains a plugin-load-time operation.
        const auto batchSite = a_moduleBase + a_profile.batchCallRva;
        const auto singleSite = a_moduleBase + a_profile.singleCallRva;
        std::uintptr_t batchTrampoline = 0;
        std::uintptr_t singleTrampoline = 0;
        if (!AllocateNear(batchSite, batchTrampoline, a_reason) ||
            !AllocateNear(singleSite, singleTrampoline, a_reason)) {
            if (batchTrampoline != 0) {
                VirtualFree(reinterpret_cast<void*>(batchTrampoline), 0, MEM_RELEASE);
            }
            if (singleTrampoline != 0) {
                VirtualFree(reinterpret_cast<void*>(singleTrampoline), 0, MEM_RELEASE);
            }
            return false;
        }
        if (!WriteTrampoline(batchTrampoline, reinterpret_cast<void*>(&OnDispatch), a_reason) ||
            !WriteTrampoline(singleTrampoline, reinterpret_cast<void*>(&OnDispatch), a_reason)) {
            VirtualFree(reinterpret_cast<void*>(batchTrampoline), 0, MEM_RELEASE);
            VirtualFree(reinterpret_cast<void*>(singleTrampoline), 0, MEM_RELEASE);
            return false;
        }

        g_applyMorphs = reinterpret_cast<ApplyMorphsFn>(a_moduleBase + a_profile.applyMorphsRva);
        const auto applyMorphs = a_moduleBase + a_profile.applyMorphsRva;
        if (!PatchCall(batchSite, batchTrampoline, applyMorphs, g_batch, a_reason)) {
            if (!g_batch.patched) {
                VirtualFree(reinterpret_cast<void*>(batchTrampoline), 0, MEM_RELEASE);
                VirtualFree(reinterpret_cast<void*>(singleTrampoline), 0, MEM_RELEASE);
            } else {
                // The batch site may still point at this trampoline. Keep it
                // alive; the unused single trampoline can be released.
                VirtualFree(reinterpret_cast<void*>(singleTrampoline), 0, MEM_RELEASE);
            }
            return false;
        }
        if (!PatchCall(singleSite, singleTrampoline, applyMorphs, g_single, a_reason)) {
            const bool singleStillPatched = g_single.patched;
            const bool batchRestored = RestoreCall(g_batch);
            if (singleStillPatched) {
                a_reason += "; single CALL site remains patched";
            }
            if (!batchRestored) {
                a_reason += "; batch CALL site remains patched";
            }
            if (singleStillPatched || !batchRestored) {
                // Keep any trampoline a still-patched site may reference;
                // free only the allocation proven unused.
                if (batchRestored) {
                    VirtualFree(reinterpret_cast<void*>(batchTrampoline), 0, MEM_RELEASE);
                }
                return false;
            }
            VirtualFree(reinterpret_cast<void*>(batchTrampoline), 0, MEM_RELEASE);
            VirtualFree(reinterpret_cast<void*>(singleTrampoline), 0, MEM_RELEASE);
            return false;
        }
        g_installed.store(true, std::memory_order_release);
        return true;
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
