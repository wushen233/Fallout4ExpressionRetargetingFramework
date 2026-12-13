#pragma once

#include <cstddef>
#include <span>

namespace ferf
{
    enum class PatchResult { Held, PreflightFailed, Installed, RolledBack, Partial };

    template<class Site>
    PatchResult InstallTransaction(std::span<Site> sites, bool executionQuiescent)
    {
        if (!executionQuiescent) {
            return PatchResult::Held;
        }
        for (auto& site : sites) {
            if (!site.Prepare()) {
                return PatchResult::PreflightFailed;
            }
        }
        for (std::size_t index = 0; index < sites.size(); ++index) {
            if (!sites[index].WriteAndVerify()) {
                bool restored = true;
                for (auto remaining = index + 1; remaining > 0; --remaining) {
                    if (!sites[remaining - 1].RestoreAndVerify()) {
                        restored = false;
                    }
                }
                return restored ? PatchResult::RolledBack : PatchResult::Partial;
            }
        }
        return PatchResult::Installed;
    }
}
