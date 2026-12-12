#include "ferf/hook_installer.h"

#include <atomic>
#include <cstring>
#include <thread>

namespace
{
    std::atomic<unsigned> g_detourCalls{ 0 };
    using VoidFn = void (*)();
    VoidFn g_originalTarget = nullptr;

    DWORD WINAPI ReturnImmediately(void*) { return 0; }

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
    const auto caller = page + 0x200;
    const auto site = caller + 4;
    const auto targetAddress = reinterpret_cast<std::uintptr_t>(target);
    const auto callerAddress = reinterpret_cast<std::uintptr_t>(caller);
    const auto siteAddress = reinterpret_cast<std::uintptr_t>(site);
    g_originalTarget = reinterpret_cast<VoidFn>(targetAddress);

    const unsigned char targetCode[] = { 0xC3 };
    std::memcpy(target, targetCode, sizeof(targetCode));
    const auto displacement = static_cast<std::int32_t>(
        reinterpret_cast<std::intptr_t>(target) -
        reinterpret_cast<std::intptr_t>(site + 5));
    const unsigned char siteCode[] = {
        0x48, 0x83, 0xEC, 0x28, // align RSP and reserve shadow space
        0xE8, static_cast<unsigned char>(displacement & 0xFF),
        static_cast<unsigned char>((displacement >> 8) & 0xFF),
        static_cast<unsigned char>((displacement >> 16) & 0xFF),
        static_cast<unsigned char>((displacement >> 24) & 0xFF),
        0x48, 0x83, 0xC4, 0x28, 0xC3
    };
    std::memcpy(caller, siteCode, sizeof(siteCode));
    auto* secondSite = site + 0x40;
    std::memcpy(secondSite - 4, siteCode, sizeof(siteCode));
    const auto secondOffset = displacement - 0x40;
    std::memcpy(secondSite + 1, &secondOffset, sizeof(secondOffset));
    DWORD oldProtect = 0;
    if (!VirtualProtect(page, pageSize, PAGE_EXECUTE_READ, &oldProtect) ||
        !FlushInstructionCache(GetCurrentProcess(), page, pageSize)) {
        VirtualFree(page, 0, MEM_RELEASE);
        return false;
    }

    using Transaction = ferf::hook::Transaction;
    using Status = ferf::hook::Status;
    using Fault = Transaction::TestFault;
    const auto detour = reinterpret_cast<void*>(&Detour);
    const std::array<ferf::hook::CallSiteSpec, 2> twoSites{{
        {siteAddress, targetAddress, detour},
        {reinterpret_cast<std::uintptr_t>(secondSite), targetAddress, detour}
    }};
    std::array<unsigned char, 5> secondOriginal{};
    std::memcpy(secondOriginal.data(), secondSite, secondOriginal.size());
    std::string reason;
    const auto firstRestored = [&] { return std::memcmp(site, siteCode + 4, 5) == 0; };
    const auto secondRestored = [&] { return std::memcmp(secondSite, secondOriginal.data(), 5) == 0; };
    for (const auto failure : {Fault::Allocation, Fault::Protect, Fault::CacheFlush}) {
        Transaction failed(twoSites);
        failed.fault = failure;
        failed.faultSite = 1;
        const auto expected = failure == Fault::Allocation ? Status::PreflightFailed : Status::RolledBack;
        MEMORY_BASIC_INFORMATION state{};
        if (failed.Install(reason) != expected || failed.PatchedCount() != 0 ||
            !firstRestored() || !secondRestored() ||
            VirtualQuery(secondSite, &state, sizeof(state)) == 0 || state.Protect != PAGE_EXECUTE_READ) {
            VirtualFree(page, 0, MEM_RELEASE);
            return false;
        }
    }

    const auto parked = CreateThread(nullptr, 0, &ReturnImmediately, nullptr, CREATE_SUSPENDED, nullptr);
    CONTEXT originalContext{};
    originalContext.ContextFlags = CONTEXT_CONTROL;
    if (!parked || !GetThreadContext(parked, &originalContext)) {
        if (parked) {
            ResumeThread(parked);
            CloseHandle(parked);
        }
        VirtualFree(page, 0, MEM_RELEASE);
        return false;
    }
    auto callContext = originalContext;
    callContext.Rip = siteAddress;
    const auto contextSet = SetThreadContext(parked, &callContext) != 0;
    Transaction busy(twoSites);
    const auto contextRejected = contextSet && busy.Install(reason) == Status::QuiesceFailed &&
        reason == "peer instruction pointer lies inside a CALL site" && firstRestored() && secondRestored();
    if (!SetThreadContext(parked, &originalContext)) {
        TerminateThread(parked, 1); // Synthetic suspended thread has never run.
        CloseHandle(parked);
        VirtualFree(page, 0, MEM_RELEASE);
        return false;
    }
    const auto originalSuspendCount = ResumeThread(parked);
    const auto parkedExited = WaitForSingleObject(parked, 5000) == WAIT_OBJECT_0;
    CloseHandle(parked);
    if (!contextRejected || originalSuspendCount != 1 || !parkedExited) {
        VirtualFree(page, 0, MEM_RELEASE);
        return false;
    }

    std::atomic_bool stop{ false };
    std::thread worker([&] {
        while (!stop.load(std::memory_order_relaxed)) {
            reinterpret_cast<VoidFn>(callerAddress)();
        }
    });

    const std::array<ferf::hook::CallSiteSpec, 1> specs{ {
        { .site = siteAddress, .target = targetAddress, .detour = reinterpret_cast<void*>(&Detour) }
    } };
    ferf::hook::Transaction transaction(specs);
    auto installed = ferf::hook::Status::QuiesceFailed;
    for (int attempt = 0; attempt < 50 && installed == ferf::hook::Status::QuiesceFailed; ++attempt) {
        installed = transaction.Install(reason);
    }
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

    stop = true;
    worker.join();
    const auto restoreRejected = transaction.Restore(reason) == ferf::hook::Status::Partial &&
        transaction.PatchedCount() == 1;
    std::array<unsigned char, 5> installedBytes{};
    std::memcpy(installedBytes.data(), site, installedBytes.size());
    const std::array<ferf::hook::CallSiteSpec, 1> conflictSpec{ {
        { .site = siteAddress, .target = targetAddress, .detour = reinterpret_cast<void*>(&Detour) }
    } };
    ferf::hook::Transaction conflict(conflictSpec);
    const auto conflictRejected = conflict.Install(reason) == ferf::hook::Status::PreflightFailed;
    std::array<unsigned char, 5> afterConflict{};
    std::memcpy(afterConflict.data(), reinterpret_cast<const void*>(siteAddress), afterConflict.size());
    Transaction residual(std::span(twoSites).last(1));
    residual.fault = Fault::RestoreProtection;
    const auto rollbackRejected = residual.Install(reason) == Status::Partial &&
        residual.PatchedCount() == 1 && secondRestored() &&
        residual.Restore(reason) == Status::Partial &&
        residual.Install(reason) == Status::Partial;
    VirtualFree(page, 0, MEM_RELEASE);
    return installedObserved && protectionRestored && patched && restoreRejected &&
        conflictRejected && rollbackRejected && installedBytes == afterConflict;
}
