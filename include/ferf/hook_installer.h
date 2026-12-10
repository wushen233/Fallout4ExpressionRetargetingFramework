#pragma once

#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ferf::hook
{
    enum class Status
    {
        Clean,
        PreflightFailed,
        QuiesceFailed,
        Installed,
        RolledBack,
        Partial
    };

    struct CallSiteSpec
    {
        std::uintptr_t site = 0;
        std::uintptr_t target = 0;
        void* detour = nullptr;
    };

    class Transaction
    {
    public:
        explicit Transaction(std::span<const CallSiteSpec> a_sites);
        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;
        ~Transaction();

        [[nodiscard]] Status Install(std::string& a_reason);
        [[nodiscard]] Status Restore(std::string& a_reason);
        [[nodiscard]] bool Installed() const noexcept;
        [[nodiscard]] std::size_t PatchedCount() const noexcept;

    private:
        struct Site
        {
            CallSiteSpec spec;
            std::array<unsigned char, 5> original{};
            std::uintptr_t trampoline = 0;
            bool patched = false;
        };

        [[nodiscard]] bool Prepare(std::string& a_reason);
        [[nodiscard]] bool SuspendOtherThreads(std::string& a_reason);
        void ResumeThreads() noexcept;
        [[nodiscard]] bool PatchOne(Site& a_site, std::string& a_reason);
        [[nodiscard]] bool RestoreOne(Site& a_site, std::string& a_reason);
        void FreeTrampolines() noexcept;

        std::vector<Site> _sites;
        std::vector<HANDLE> _threads;
        bool _installed = false;
    };
}
