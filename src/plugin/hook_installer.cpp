#include "ferf/hook_installer.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <optional>
#include <tlhelp32.h>

namespace ferf::hook
{
    namespace
    {
        constexpr std::size_t kHookSize = 5;
        constexpr std::size_t kTrampolineSize = 14;

        [[nodiscard]] std::optional<std::vector<DWORD>> ProcessThreadIds()
        {
            std::vector<DWORD> result;
            const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            if (snapshot == INVALID_HANDLE_VALUE) {
                return std::nullopt;
            }
            THREADENTRY32 entry{};
            entry.dwSize = sizeof(entry);
            if (Thread32First(snapshot, &entry)) {
                do {
                    if (entry.th32OwnerProcessID == GetCurrentProcessId() &&
                        entry.th32ThreadID != GetCurrentThreadId()) {
                        result.push_back(entry.th32ThreadID);
                    }
                } while (Thread32Next(snapshot, &entry));
            }
            CloseHandle(snapshot);
            return result;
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
            std::string& a_reason)
        {
            MEMORY_BASIC_INFORMATION info{};
            if (VirtualQuery(reinterpret_cast<const void*>(a_site), &info, sizeof(info)) == 0 ||
                info.State != MEM_COMMIT ||
                (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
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
        if (!_installed && PatchedCount() == 0) {
            FreeTrampolines();
        }
    }

    bool Transaction::Prepare(std::string& a_reason)
    {
        for (auto& site : _sites) {
            if (site.spec.site == 0 || site.spec.target == 0 || site.spec.detour == nullptr) {
                a_reason = "incomplete CALL site specification";
                return false;
            }
            if (!VerifySite(site.spec.site, site.spec.target, site.original, a_reason)) {
                return false;
            }
            if (!AllocateNear(site.spec.site, site.trampoline, a_reason) ||
                !WriteTrampoline(site.trampoline, site.spec.detour, a_reason)) {
                return false;
            }
        }
        return true;
    }

    bool Transaction::SuspendOtherThreads(std::string& a_reason)
    {
        std::vector<DWORD> known;
        for (int pass = 0; pass < 6; ++pass) {
            bool added = false;
            const auto ids = ProcessThreadIds();
            if (!ids) {
                a_reason = "thread snapshot failed";
                return false;
            }
            for (const auto id : *ids) {
                if (std::find(known.begin(), known.end(), id) != known.end()) {
                    continue;
                }
                const auto handle = OpenThread(
                    THREAD_SUSPEND_RESUME | THREAD_QUERY_LIMITED_INFORMATION,
                    FALSE,
                    id);
                if (!handle) {
                    if (GetLastError() != ERROR_INVALID_PARAMETER) {
                        a_reason = "OpenThread failed";
                        return false;
                    }
                    continue;
                }
                if (SuspendThread(handle) == static_cast<DWORD>(-1)) {
                    const auto error = GetLastError();
                    CloseHandle(handle);
                    if (error != ERROR_INVALID_PARAMETER) {
                        a_reason = "SuspendThread failed";
                        return false;
                    }
                    continue;
                }
                _threads.push_back(handle);
                known.push_back(id);
                added = true;
            }
            if (!added) {
                return true;
            }
        }
        a_reason = "thread set did not become stable";
        return false;
    }

    void Transaction::ResumeThreads() noexcept
    {
        for (const auto handle : _threads) {
            ResumeThread(handle);
            CloseHandle(handle);
        }
        _threads.clear();
    }

    bool Transaction::PatchOne(Site& a_site, std::string& a_reason)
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
        if (!VirtualProtect(
                reinterpret_cast<void*>(a_site.spec.site),
                kHookSize,
                PAGE_EXECUTE_READWRITE,
                &oldProtect)) {
            a_reason = "CALL page protection failed";
            return false;
        }
        std::memcpy(reinterpret_cast<void*>(a_site.spec.site), patch.data(), patch.size());
        a_site.patched = true;
        const auto flushed = FlushInstructionCache(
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
        if (!flushed || !written || !restoredProtect) {
            a_reason = !flushed ? "CALL cache flush failed" :
                !written ? "CALL write verification failed" :
                "CALL page protection restore failed";
            return false;
        }
        a_site.patched = true;
        return true;
    }

    bool Transaction::RestoreOne(Site& a_site, std::string& a_reason)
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
            VirtualProtect(
                reinterpret_cast<void*>(a_site.spec.site),
                kHookSize,
                oldProtect,
                &ignored) != 0;
        a_site.patched = !written;
        if (!flushed || !written || !restoredProtect) {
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
        if (_installed) {
            return Status::Installed;
        }
        if (!Prepare(a_reason)) {
            FreeTrampolines();
            return Status::PreflightFailed;
        }
        if (!SuspendOtherThreads(a_reason)) {
            ResumeThreads();
            FreeTrampolines();
            return Status::QuiesceFailed;
        }

        std::size_t applied = 0;
        for (; applied < _sites.size(); ++applied) {
            if (!PatchOne(_sites[applied], a_reason)) {
                break;
            }
        }
        if (applied != _sites.size()) {
            bool restored = true;
            if (_sites[applied].patched &&
                !RestoreOne(_sites[applied], a_reason)) {
                restored = false;
            }
            for (std::size_t index = applied; index > 0; --index) {
                if (!RestoreOne(_sites[index - 1], a_reason)) {
                    restored = false;
                }
            }
            ResumeThreads();
            if (!restored) {
                return Status::Partial;
            }
            FreeTrampolines();
            return Status::RolledBack;
        }

        _installed = true;
        ResumeThreads();
        return Status::Installed;
    }

    Status Transaction::Restore(std::string& a_reason)
    {
        if (!_installed) {
            FreeTrampolines();
            return Status::Clean;
        }
        if (!SuspendOtherThreads(a_reason)) {
            ResumeThreads();
            return Status::Partial;
        }
        bool restored = true;
        for (auto& site : _sites) {
            if (!RestoreOne(site, a_reason)) {
                restored = false;
            }
        }
        ResumeThreads();
        if (!restored) {
            return Status::Partial;
        }
        _installed = false;
        FreeTrampolines();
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
