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

        struct HookSite
        {
            std::uintptr_t address = 0;
            std::array<std::uint8_t, kHookSize> original{};
            bool valid = false;
        };

        Config g_config;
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

        [[nodiscard]] bool MakeWritable(std::uintptr_t a_address, std::size_t a_size, DWORD& a_oldProtect)
        {
            return VirtualProtect(
                       reinterpret_cast<void*>(a_address),
                       a_size,
                       PAGE_EXECUTE_READWRITE,
                       &a_oldProtect) != 0;
        }

        void RestoreProtect(std::uintptr_t a_address, std::size_t a_size, DWORD a_oldProtect)
        {
            DWORD ignored = 0;
            VirtualProtect(reinterpret_cast<void*>(a_address), a_size, a_oldProtect, &ignored);
        }

        [[nodiscard]] bool PatchCall(std::uintptr_t a_callSite, void* a_detour, HookSite& a_site, std::string& a_reason)
        {
            const auto detour = reinterpret_cast<std::intptr_t>(a_detour);
            const auto next = static_cast<std::intptr_t>(a_callSite + kHookSize);
            const auto displacement = detour - next;
            if (displacement < std::numeric_limits<std::int32_t>::min() ||
                displacement > std::numeric_limits<std::int32_t>::max()) {
                a_reason = "detour is out of rel32 range";
                return false;
            }

            std::array<std::uint8_t, kHookSize> patch{};
            patch[0] = 0xE8;
            const auto rel = static_cast<std::int32_t>(displacement);
            std::memcpy(patch.data() + 1, &rel, sizeof(rel));

            std::memcpy(a_site.original.data(), reinterpret_cast<const void*>(a_callSite), kHookSize);
            a_site.address = a_callSite;
            a_site.valid = true;

            DWORD oldProtect = 0;
            if (!MakeWritable(a_callSite, kHookSize, oldProtect)) {
                a_reason = "VirtualProtect failed for CALL site";
                return false;
            }
            std::memcpy(reinterpret_cast<void*>(a_callSite), patch.data(), patch.size());
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(a_callSite), kHookSize);
            RestoreProtect(a_callSite, kHookSize, oldProtect);

            if (std::memcmp(reinterpret_cast<const void*>(a_callSite), patch.data(), patch.size()) != 0) {
                a_reason = "CALL patch verification failed";
                return false;
            }
            return true;
        }

        void RestoreCall(HookSite& a_site)
        {
            if (!a_site.valid) {
                return;
            }
            DWORD oldProtect = 0;
            if (MakeWritable(a_site.address, kHookSize, oldProtect)) {
                std::memcpy(
                    reinterpret_cast<void*>(a_site.address),
                    a_site.original.data(),
                    a_site.original.size());
                FlushInstructionCache(
                    GetCurrentProcess(),
                    reinterpret_cast<const void*>(a_site.address),
                    kHookSize);
                RestoreProtect(a_site.address, kHookSize, oldProtect);
            }
            a_site.valid = false;
        }

        void OnDispatch(
            void* a_morphData,
            std::uint32_t a_count,
            std::uint32_t* a_indices,
            float* a_weights,
            RE::BSTriShape* a_geometry) noexcept
        {
            const auto calls = g_stats.calls.fetch_add(1, std::memory_order_relaxed) + 1;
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

            if (g_config.sampleEvery != 0 && calls % g_config.sampleEvery == 0 &&
                a_count != 0 && a_indices != nullptr) {
                REX::INFO(
                    "[FERF] dispatcher sample calls={} count={} firstIndex={} lastIndex={} geometry={}",
                    calls,
                    a_count,
                    a_indices[0],
                    a_indices[a_count - 1],
                    static_cast<const void*>(a_geometry));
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
            } else if (section == "Diagnostics" && key == "SampleEvery") {
                try {
                    config.sampleEvery = static_cast<std::uint32_t>(std::stoul(value));
                } catch (...) {
                    config.sampleEvery = 60;
                }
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
        if (!PatchCall(
                a_moduleBase + a_profile.batchCallRva,
                reinterpret_cast<void*>(&OnDispatch),
                g_batch,
                a_reason)) {
            RestoreCall(g_batch);
            return false;
        }
        if (!PatchCall(
                a_moduleBase + a_profile.singleCallRva,
                reinterpret_cast<void*>(&OnDispatch),
                g_single,
                a_reason)) {
            RestoreCall(g_single);
            RestoreCall(g_batch);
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
