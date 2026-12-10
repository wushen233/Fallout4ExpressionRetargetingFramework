#include "ferf/hook_installer.h"

#include <atomic>
#include <cstring>
#include <thread>

namespace
{
    std::atomic<unsigned> g_detourCalls{ 0 };
    using VoidFn = void (*)();
    VoidFn g_originalTarget = nullptr;

    void Detour()
    {
        ++g_detourCalls;
        if (g_originalTarget) {
            g_originalTarget();
        }
    }
}

bool TestWin32HookInstaller()
{
    constexpr std::size_t pageSize = 0x1000;
    auto* page = static_cast<unsigned char*>(VirtualAlloc(
        nullptr,
        pageSize * 2,
        MEM_RESERVE | MEM_COMMIT,
        PAGE_EXECUTE_READWRITE));
    if (!page) {
        return false;
    }
    const auto target = page + 0x100;
    const auto site = page + 0x200;
    const auto targetAddress = reinterpret_cast<std::uintptr_t>(target);
    const auto siteAddress = reinterpret_cast<std::uintptr_t>(site);
    g_originalTarget = reinterpret_cast<VoidFn>(targetAddress);

    const unsigned char targetCode[] = { 0xC3 };
    std::memcpy(target, targetCode, sizeof(targetCode));
    const auto displacement = static_cast<std::int32_t>(
        reinterpret_cast<std::intptr_t>(target) -
        reinterpret_cast<std::intptr_t>(site + 5));
    const unsigned char siteCode[] = {
        0xE8, static_cast<unsigned char>(displacement & 0xFF),
        static_cast<unsigned char>((displacement >> 8) & 0xFF),
        static_cast<unsigned char>((displacement >> 16) & 0xFF),
        static_cast<unsigned char>((displacement >> 24) & 0xFF),
        0xC3
    };
    std::memcpy(site, siteCode, sizeof(siteCode));
    DWORD oldProtect = 0;
    if (!VirtualProtect(page, pageSize, PAGE_EXECUTE_READ, &oldProtect)) {
        VirtualFree(page, 0, MEM_RELEASE);
        return false;
    }

    std::atomic_bool stop{ false };
    std::thread worker([&] {
        while (!stop.load(std::memory_order_relaxed)) {
            reinterpret_cast<VoidFn>(siteAddress)();
        }
    });

    const std::array<ferf::hook::CallSiteSpec, 1> specs{ {
        { .site = siteAddress, .target = targetAddress, .detour = reinterpret_cast<void*>(&Detour) }
    } };
    ferf::hook::Transaction transaction(specs);
    std::string reason;
    const auto installed = transaction.Install(reason);
    if (installed != ferf::hook::Status::Installed) {
        stop = true;
        worker.join();
        VirtualFree(page, 0, MEM_RELEASE);
        return false;
    }

    for (int attempts = 0; attempts < 100 && g_detourCalls.load() == 0; ++attempts) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const auto installedObserved = g_detourCalls.load() != 0;
    MEMORY_BASIC_INFORMATION info{};
    const auto protectionRestored =
        VirtualQuery(site, &info, sizeof(info)) != 0 &&
        (info.Protect & 0xFF) == PAGE_EXECUTE_READ;
    const auto patched = transaction.PatchedCount() == 1;

    const auto restored = transaction.Restore(reason);
    stop = true;
    worker.join();
    const auto restoredObserved = restored == ferf::hook::Status::Clean &&
        transaction.PatchedCount() == 0;
    std::array<unsigned char, 5> restoredBytes{};
    std::memcpy(restoredBytes.data(), reinterpret_cast<const void*>(siteAddress), restoredBytes.size());
    const std::array<ferf::hook::CallSiteSpec, 1> conflictSpec{ {
        { .site = siteAddress, .target = targetAddress + 1, .detour = reinterpret_cast<void*>(&Detour) }
    } };
    ferf::hook::Transaction conflict(conflictSpec);
    const auto conflictRejected = conflict.Install(reason) == ferf::hook::Status::PreflightFailed;
    std::array<unsigned char, 5> afterConflict{};
    std::memcpy(afterConflict.data(), reinterpret_cast<const void*>(siteAddress), afterConflict.size());
    VirtualFree(page, 0, MEM_RELEASE);
    return installedObserved && protectionRestored && patched && restoredObserved &&
        conflictRejected && restoredBytes == afterConflict;
}
