#include "ferf/hook_installer.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

#include <winternl.h>
#include <memory>

namespace ferf::hook
{
    namespace
    {
        constexpr std::size_t kHookSize = 5;
        constexpr std::size_t kTrampolineSize = 14;

        using ThreadIds = std::array<DWORD, 512>;
        using QuerySystem = NTSTATUS (NTAPI*)(SYSTEM_INFORMATION_CLASS, PVOID, ULONG, PULONG);
        constexpr ULONG kSnapshotBytes = 4 * 1024 * 1024;

        [[nodiscard]] bool ProcessThreadIds(
            QuerySystem query, std::span<std::byte> buffer, ThreadIds& ids, std::size_t& count) noexcept
        {
            ULONG length = 0;
            if (query(SystemProcessInformation, buffer.data(),
                      static_cast<ULONG>(buffer.size()), &length) != 0 || length > buffer.size()) {
                return false;
            }

            const auto pid = GetCurrentProcessId();
            const auto self = GetCurrentThreadId();
            for (std::size_t offset = 0; offset < length;) {
                if (length - offset < sizeof(SYSTEM_PROCESS_INFORMATION)) {
                    return false;
                }
                const auto& process = *reinterpret_cast<const SYSTEM_PROCESS_INFORMATION*>(buffer.data() + offset);
                const auto extent = process.NextEntryOffset ? process.NextEntryOffset : length - offset;
                if (extent < sizeof(process) || extent > length - offset ||
                    extent % alignof(SYSTEM_PROCESS_INFORMATION) != 0) {
                    return false;
                }
                if (reinterpret_cast<std::uintptr_t>(process.UniqueProcessId) == pid) {
                    if (process.NumberOfThreads == 0 || process.NumberOfThreads > ids.size() ||
                        process.NumberOfThreads > (extent - sizeof(process)) / sizeof(SYSTEM_THREAD_INFORMATION)) {
                        return false;
                    }
                    const auto* threads = reinterpret_cast<const SYSTEM_THREAD_INFORMATION*>(&process + 1);
                    count = 0;
                    bool foundSelf = false;
                    for (ULONG index = 0; index < process.NumberOfThreads; ++index) {
                        const auto& client = threads[index].ClientId;
                        const auto thread = reinterpret_cast<std::uintptr_t>(client.UniqueThread);
                        if (reinterpret_cast<std::uintptr_t>(client.UniqueProcess) != pid ||
                            thread == 0 || thread > MAXDWORD) {
                            return false;
                        }
                        if (thread == self) {
                            foundSelf = true;
                        } else {
                            ids[count++] = static_cast<DWORD>(thread);
                        }
                    }
                    return foundSelf;
                }
                offset += extent;
            }
            return false;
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
            a_reason = "no near executable allocation";
            return false;
        }

        [[nodiscard]] bool WriteTrampoline(
            std::uintptr_t a_trampoline,
            void* a_detour,
            std::string& a_reason)
        {
            std::array<std::uint8_t, kTrampolineSize> code{};
            code[0] = 0xFF;
            code[1] = 0x25;
            const auto target = reinterpret_cast<std::uint64_t>(a_detour);
            std::memcpy(code.data() + 6, &target, sizeof(target));
            std::memcpy(reinterpret_cast<void*>(a_trampoline), code.data(), code.size());
            if (!FlushInstructionCache(
                    GetCurrentProcess(),
                    reinterpret_cast<const void*>(a_trampoline),
                    code.size())) {
                a_reason = "trampoline cache flush failed";
                return false;
            }
            if (std::memcmp(
                    reinterpret_cast<const void*>(a_trampoline),
                    code.data(),
                    code.size()) != 0) {
                a_reason = "trampoline write verification failed";
                return false;
            }
            DWORD oldProtect = 0;
            if (!VirtualProtect(
                    reinterpret_cast<void*>(a_trampoline),
                    kTrampolineSize,
                    PAGE_EXECUTE_READ,
                    &oldProtect)) {
                a_reason = "trampoline protection failed";
                return false;
            }
            return true;
        }

        [[nodiscard]] bool VerifySite(
            const std::uintptr_t a_site,
            const std::uintptr_t a_target,
            std::array<unsigned char, kHookSize>& a_original,
            const char*& a_reason) noexcept
        {
            MEMORY_BASIC_INFORMATION info{};
            if (VirtualQuery(reinterpret_cast<const void*>(a_site), &info, sizeof(info)) == 0 ||
                info.State != MEM_COMMIT ||
                (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0 ||
                a_site + kHookSize > reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize) {
                a_reason = "CALL site is not readable";
                return false;
            }
            std::memcpy(a_original.data(), reinterpret_cast<const void*>(a_site), a_original.size());
            if (a_original[0] != 0xE8) {
                a_reason = "CALL site does not start with E8";
                return false;
            }
            std::int32_t displacement = 0;
            std::memcpy(&displacement, a_original.data() + 1, sizeof(displacement));
            const auto actual = a_site + kHookSize + static_cast<std::intptr_t>(displacement);
            if (actual != a_target) {
                a_reason = "CALL target changed";
                return false;
            }
            return true;
        }
    }

    Transaction::Transaction(std::span<const CallSiteSpec> a_sites)
    {
        _sites.reserve(a_sites.size());
        for (const auto& spec : a_sites) {
            _sites.push_back(Site{ spec });
        }
    }

    Transaction::~Transaction()
    {
        if (!_everPublished && !_residual) {
            FreeTrampolines();
        }
    }

    bool Transaction::Prepare(std::string& a_reason)
    {
        for (std::size_t index = 0; index < _sites.size(); ++index) {
            auto& site = _sites[index];
            for (std::size_t prior = 0; prior < index; ++prior) {
                const auto address = _sites[prior].spec.site;
                const auto distance = address > site.spec.site ? address - site.spec.site : site.spec.site - address;
                if (distance < kHookSize) {
                    a_reason = "overlapping CALL site specifications";
                    return false;
                }
            }
            if (site.spec.site == 0 || site.spec.target == 0 || site.spec.detour == nullptr) {
                a_reason = "incomplete CALL site specification";
                return false;
            }
            const char* reason = nullptr;
            if (!VerifySite(site.spec.site, site.spec.target, site.original, reason)) {
                a_reason = reason;
                return false;
            }
            SYSTEM_INFO system{};
            GetSystemInfo(&system);
            MEMORY_BASIC_INFORMATION memory{};
            if (site.spec.site % system.dwPageSize > system.dwPageSize - kHookSize ||
                VirtualQuery(reinterpret_cast<void*>(site.spec.site), &memory, sizeof(memory)) == 0 ||
                memory.Protect != PAGE_EXECUTE_READ) {
                a_reason = "CALL must lie within one execute/read page";
                return false;
            }
            site.originalProtection = memory.Protect;
#ifdef FERF_TEST_INSTALLER_FAULTS
            if (fault == TestFault::Allocation && &site == &_sites[faultSite]) {
                a_reason = "injected trampoline allocation failure";
                return false;
            }
#endif
            if (!AllocateNear(site.spec.site, site.trampoline, a_reason) ||
                !WriteTrampoline(site.trampoline, site.spec.detour, a_reason)) {
                return false;
            }
        }
        return true;
    }

    bool Transaction::SuspendOtherThreads(std::span<std::byte> buffer, const char*& reason) noexcept
    {
        const auto ntdll = GetModuleHandleW(L"ntdll.dll");
        const auto query = ntdll ? reinterpret_cast<QuerySystem>(
            GetProcAddress(ntdll, "NtQuerySystemInformation")) : nullptr;
        ThreadIds ids{};
        ThreadIds verification{};
        std::size_t count = 0;
        std::size_t verifiedCount = 0;
        if (!query || !ProcessThreadIds(query, buffer, ids, count)) {
            reason = "initial thread enumeration failed";
            return false;
        }
        for (std::size_t index = 0; index < count; ++index) {
            const auto handle = OpenThread(
                THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
                FALSE, ids[index]);
            if (!handle || GetThreadId(handle) != ids[index] ||
                GetProcessIdOfThread(handle) != GetCurrentProcessId()) {
                if (handle) {
                    CloseHandle(handle);
                }
                for (std::size_t opened = 0; opened < _threadCount; ++opened) {
                    CloseHandle(_threads[opened]);
                }
                _threadCount = 0;
                reason = "could not validate peer thread identity";
                return false;
            }
            _threads[index] = handle;
            ++_threadCount;
        }

        std::size_t suspended = 0;
        for (; suspended < count; ++suspended) {
            if (SuspendThread(_threads[suspended]) == static_cast<DWORD>(-1)) {
                break;
            }
        }
        for (std::size_t index = suspended; index < count; ++index) {
            CloseHandle(_threads[index]);
        }
        _threadCount = suspended;
        if (suspended != count) {
            reason = "peer thread suspension failed";
            return false;
        }

        for (std::size_t index = 0; index < count; ++index) {
            CONTEXT context{};
            context.ContextFlags = CONTEXT_CONTROL;
            if (WaitForSingleObject(_threads[index], 0) != WAIT_TIMEOUT ||
                !GetThreadContext(_threads[index], &context)) {
                reason = "peer thread context unavailable";
                return false;
            }
            for (const auto& site : _sites) {
                if (context.Rip >= site.spec.site && context.Rip - site.spec.site < kHookSize) {
                    reason = "peer instruction pointer lies inside a CALL site";
                    return false;
                }
            }
        }
        if (!ProcessThreadIds(query, buffer, verification, verifiedCount) || count != verifiedCount ||
            !std::is_permutation(ids.begin(), ids.begin() + count, verification.begin())) {
            reason = "thread set changed during suspension";
            return false;
        }
        // Holding the original handles lets us reject a terminated identity even
        // if a newly enumerated thread happened to reuse its numeric ID.
        for (std::size_t index = 0; index < count; ++index) {
            if (WaitForSingleObject(_threads[index], 0) != WAIT_TIMEOUT) {
                reason = "peer thread identity changed";
                return false;
            }
        }
        return true;
    }

    bool Transaction::ResumeThreads() noexcept
    {
        bool restored = true;
        for (std::size_t index = 0; index < _threadCount; ++index) {
            const auto handle = _threads[index];
            const auto count = ResumeThread(handle);
            if (count == static_cast<DWORD>(-1) || count == 0) {
                restored = false;
            }
            CloseHandle(handle);
        }
        _threadCount = 0;
        return restored;
    }

    bool Transaction::PatchOne(Site& a_site, const char*& a_reason) noexcept
    {
        std::array<unsigned char, kHookSize> check{};
        if (!VerifySite(a_site.spec.site, a_site.spec.target, check, a_reason) ||
            std::memcmp(check.data(), a_site.original.data(), check.size()) != 0) {
            a_reason = "CALL site changed after quiescence";
            return false;
        }

        const auto displacement =
            static_cast<std::int64_t>(a_site.trampoline) -
            static_cast<std::int64_t>(a_site.spec.site + kHookSize);
        if (displacement < (std::numeric_limits<std::int32_t>::min)() ||
            displacement > (std::numeric_limits<std::int32_t>::max)()) {
            a_reason = "trampoline is outside CALL range";
            return false;
        }

        std::array<unsigned char, kHookSize> patch{};
        patch[0] = 0xE8;
        const auto relative = static_cast<std::int32_t>(displacement);
        std::memcpy(patch.data() + 1, &relative, sizeof(relative));

        DWORD oldProtect = 0;
#ifdef FERF_TEST_INSTALLER_FAULTS
        if (fault == TestFault::Protect && &a_site == &_sites[faultSite]) {
            a_reason = "injected CALL protection failure";
            return false;
        }
#endif
        if (!VirtualProtect(
                reinterpret_cast<void*>(a_site.spec.site),
                kHookSize,
                PAGE_EXECUTE_READWRITE,
                &oldProtect)) {
            a_reason = "CALL page protection failed";
            return false;
        }
        if (oldProtect != a_site.originalProtection) {
            DWORD ignored = 0;
            if (!VirtualProtect(reinterpret_cast<void*>(a_site.spec.site), kHookSize, oldProtect, &ignored)) {
                a_site.patched = true;
            }
            a_reason = "CALL page protection changed after preflight";
            return false;
        }
        _everPublished = true;
        std::memcpy(reinterpret_cast<void*>(a_site.spec.site), patch.data(), patch.size());
        a_site.patched = true;
        auto flushed = FlushInstructionCache(
            GetCurrentProcess(),
            reinterpret_cast<const void*>(a_site.spec.site),
            kHookSize);
        const auto written =
            std::memcmp(
                reinterpret_cast<const void*>(a_site.spec.site),
                patch.data(),
                patch.size()) == 0;
        DWORD ignored = 0;
        const auto restoredProtect =
            VirtualProtect(
                reinterpret_cast<void*>(a_site.spec.site),
                kHookSize,
                oldProtect,
                &ignored) != 0;
#ifdef FERF_TEST_INSTALLER_FAULTS
        if ((fault == TestFault::CacheFlush || fault == TestFault::RestoreProtection) &&
            &a_site == &_sites[faultSite]) {
            flushed = false;
        }
#endif
        MEMORY_BASIC_INFORMATION protection{};
        const auto protectionMatches = restoredProtect &&
            VirtualQuery(reinterpret_cast<void*>(a_site.spec.site), &protection, sizeof(protection)) != 0 &&
            protection.Protect == a_site.originalProtection;
        if (!flushed || !written || !protectionMatches) {
            a_reason = !flushed ? "CALL cache flush failed" :
                !written ? "CALL write verification failed" :
                "CALL page protection restore failed";
            return false;
        }
        a_site.patched = true;
        return true;
    }

    bool Transaction::RestoreOne(Site& a_site, const char*& a_reason) noexcept
    {
        if (!a_site.patched) {
            return true;
        }
        DWORD oldProtect = 0;
        if (!VirtualProtect(
                reinterpret_cast<void*>(a_site.spec.site),
                kHookSize,
                PAGE_EXECUTE_READWRITE,
                &oldProtect)) {
            a_reason = "CALL restore page protection failed";
            return false;
        }
        std::memcpy(
            reinterpret_cast<void*>(a_site.spec.site),
            a_site.original.data(),
            a_site.original.size());
        const auto flushed = FlushInstructionCache(
            GetCurrentProcess(),
            reinterpret_cast<const void*>(a_site.spec.site),
            kHookSize);
        const auto written =
            std::memcmp(
                reinterpret_cast<const void*>(a_site.spec.site),
                a_site.original.data(),
                a_site.original.size()) == 0;
        DWORD ignored = 0;
        const auto restoredProtect =
#ifdef FERF_TEST_INSTALLER_FAULTS
            !(fault == TestFault::RestoreProtection && &a_site == &_sites[faultSite]) &&
#endif
            VirtualProtect(
                reinterpret_cast<void*>(a_site.spec.site),
                kHookSize,
                a_site.originalProtection,
                &ignored) != 0;
        MEMORY_BASIC_INFORMATION protection{};
        const auto protectionMatches = restoredProtect &&
            VirtualQuery(reinterpret_cast<void*>(a_site.spec.site), &protection, sizeof(protection)) != 0 &&
            protection.Protect == a_site.originalProtection;
        a_site.patched = !flushed || !written || !protectionMatches;
        if (a_site.patched) {
            a_reason = !flushed ? "CALL restore cache flush failed" :
                !written ? "CALL restore verification failed" :
                "CALL restore page protection failed";
            return false;
        }
        return true;
    }

    void Transaction::FreeTrampolines() noexcept
    {
        for (auto& site : _sites) {
            if (site.trampoline != 0) {
                VirtualFree(reinterpret_cast<void*>(site.trampoline), 0, MEM_RELEASE);
                site.trampoline = 0;
            }
        }
    }

    Status Transaction::Install(std::string& a_reason)
    {
        if (_residual) {
            a_reason = "residual state requires process exit";
            return Status::Partial;
        }
        if (_installed) {
            return Status::Installed;
        }
        if (_sites.empty() || !Prepare(a_reason)) {
            FreeTrampolines();
            return Status::PreflightFailed;
        }

        const auto buffer = std::make_unique_for_overwrite<std::byte[]>(kSnapshotBytes);
        // Commit the buffer's pages before parking any peer thread.
        std::memset(buffer.get(), 0, kSnapshotBytes);
        const char* reason = "";
        const auto patch = [&]() noexcept {
            if (!SuspendOtherThreads({buffer.get(), kSnapshotBytes}, reason)) {
                return Status::QuiesceFailed;
            }
            for (const auto& site : _sites) {
                std::array<unsigned char, kHookSize> check{};
                if (!VerifySite(site.spec.site, site.spec.target, check, reason) || check != site.original) {
                    reason = "CALL site changed after quiescence";
                    return Status::QuiesceFailed;
                }
            }
            for (std::size_t index = 0; index < _sites.size(); ++index) {
                if (PatchOne(_sites[index], reason)) {
                    continue;
                }
                bool restored = true;
                for (std::size_t rollback = index + 1; rollback != 0; --rollback) {
                    restored = RestoreOne(_sites[rollback - 1], reason) && restored;
                }
                return restored ? Status::RolledBack : Status::Partial;
            }
            return Status::Installed;
        };
        auto status = patch();
        if (!ResumeThreads()) {
#ifndef FERF_TEST_INSTALLER_FAULTS
            // A suspended owner may hold logging or allocator locks.
            TerminateProcess(GetCurrentProcess(), ERROR_INVALID_STATE);
#endif
            reason = "peer thread resume failed; exit the process";
            status = Status::Partial;
        }
        _residual = status == Status::Partial;
        _installed = status == Status::Installed;
        if (!_everPublished && !_residual) {
            FreeTrampolines();
        }
        a_reason = reason;
        return status;
    }

    Status Transaction::Restore(std::string& a_reason)
    {
        if (_installed || _residual || _everPublished) {
            a_reason = "hot restoration is disabled; exit the process";
            return Status::Partial;
        }
        return Status::Clean;
    }

    bool Transaction::Installed() const noexcept
    {
        return _installed;
    }

    std::size_t Transaction::PatchedCount() const noexcept
    {
        return static_cast<std::size_t>(
            std::count_if(_sites.begin(), _sites.end(), [](const Site& a_site) {
                return a_site.patched;
            }));
    }
}
