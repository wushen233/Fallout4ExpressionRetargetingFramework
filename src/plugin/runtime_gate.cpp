#include "pch.h"

#include "runtime_gate.h"

namespace ferf::runtime
{
    namespace
    {
        constexpr std::array<std::uint8_t, 16> kApplyMorphsPrologue{
            0x48, 0x89, 0x5C, 0x24, 0x08,
            0x48, 0x89, 0x6C, 0x24, 0x10,
            0x48, 0x89, 0x74, 0x24, 0x18,
            0x57
        };

        constexpr std::array<std::uint8_t, 16> kResetHelperPrologue{
            0x48, 0x89, 0x5C, 0x24, 0x10,
            0x48, 0x89, 0x74, 0x24, 0x18,
            0x57, 0x48, 0x83, 0xEC, 0x30, 0x48
        };

        constexpr std::array<std::uint8_t, 16> kCommitPrologue{
            0x48, 0x89, 0x5C, 0x24, 0x08,
            0x48, 0x89, 0x6C, 0x24, 0x10,
            0x48, 0x89, 0x74, 0x24, 0x18, 0x57
        };

        constexpr std::array<std::uint8_t, 16> kFeatureCommitPrologue{
            0x48, 0x8B, 0xC4, 0x44, 0x88, 0x48, 0x20, 0x41,
            0x56, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x89, 0x68
        };

        constexpr std::array<std::uint8_t, 16> kOgHeadBatchPrologue{
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81,
            0xEC, 0xF0, 0x01, 0x00, 0x00, 0xF3, 0x0F, 0x10
        };

        constexpr std::array<std::uint8_t, 16> kAeHeadBatchPrologue{
            0x40, 0x53, 0x48, 0x81, 0xEC, 0xF0, 0x01, 0x00,
            0x00, 0xF3, 0x0F, 0x10, 0x05, 0x27, 0x0B, 0x24
        };

        constexpr std::array<std::uint8_t, 16> kUpdatePrologue{
            0x4C, 0x8B, 0xDC, 0x53, 0x48, 0x81, 0xEC, 0x90,
            0x00, 0x00, 0x00, 0x0F, 0xB7, 0x81, 0x32, 0x01
        };
        constexpr std::array<std::uint8_t, 16> kOgResolvePrologue{
            0x48, 0x89, 0x5C, 0x24, 0x18, 0x57, 0x48, 0x83,
            0xEC, 0x20, 0x33, 0xFF, 0x48, 0x85, 0xC9, 0x74
        };
        constexpr std::array<std::uint8_t, 16> kAeResolvePrologue{
            0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x85,
            0xFF, 0xFF, 0xFF, 0x48, 0x8B, 0xD8, 0x48, 0x85
        };

        // Evidence: FERF-01 native binary audit. Both profiles share the same
        // first-16-byte prologue, but the RVAs and CALL displacements differ.
        constexpr Profile kOg{
            Kind::Og110163,
            "OG 1.10.163 (1.10.163.0)",
            0x683C90,
            kApplyMorphsPrologue,
            0x685E0E,
            0x685EA2,
            0x678E40,
            kResetHelperPrologue,
            0x685B56,
            0x685BC8,
            0x1BC3540,
            kCommitPrologue,
            0x1BC3650,
            kFeatureCommitPrologue,
            0x678F68,
            0x678F25,
            0x685C0F,
            0x685C80,
            kOgHeadBatchPrologue, 0x685A60, 0x6861D2, 0xD39740, 0x685B08, 0x687D80
        };

        constexpr Profile kAe{
            Kind::Ae111240,
            "AE 1.11.240 (1.11.240.0)",
            0x6E6980,
            kApplyMorphsPrologue,
            0x6E8CDB,
            0x6E8D62,
            0x6DE390,
            kResetHelperPrologue,
            0x6E87F4,
            0x6E886A,
            0x16E4F60,
            kCommitPrologue,
            0x16E5060,
            kFeatureCommitPrologue,
            0x6DE47E,
            0x6DE456,
            0x6E88B1,
            0x6E8920,
            kAeHeadBatchPrologue, 0x6E86F0, 0x6E90B3, 0xC348C0, 0x6E87A6, 0x6EA7B0
        };
    }

    const Profile& Select(const REL::Version& a_version) noexcept
    {
        static constexpr Profile unsupported{};
        if (a_version == F4SE::RUNTIME_1_10_163) {
            return kOg;
        }
        if (a_version == F4SE::RUNTIME_1_11_240) {
            return kAe;
        }
        return unsupported;
    }

    namespace
    {
        [[nodiscard]] bool IsReadable(std::uintptr_t a_address, std::size_t a_size)
        {
            MEMORY_BASIC_INFORMATION info{};
            if (VirtualQuery(reinterpret_cast<const void*>(a_address), &info, sizeof(info)) == 0) {
                return false;
            }
            if (info.State != MEM_COMMIT) {
                return false;
            }
            if ((info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
                return false;
            }
            const auto protect = info.Protect & 0xFF;
            if (protect == PAGE_EXECUTE) {
                return false;
            }
            const auto regionEnd = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
            return a_address + a_size <= regionEnd;
        }

        [[nodiscard]] bool VerifyCallSite(
            std::uintptr_t a_moduleBase,
            std::uint32_t a_callRva,
            std::uint32_t a_expectedTargetRva,
            std::string& a_reason)
        {
            const auto address = a_moduleBase + a_callRva;
            if (!IsReadable(address, 5)) {
                a_reason = "CALL site is not readable";
                return false;
            }
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
            if (bytes[0] != 0xE8) {
                a_reason = "CALL site does not start with E8";
                return false;
            }
            std::int32_t displacement = 0;
            std::memcpy(&displacement, bytes + 1, sizeof(displacement));
            const auto target = address + 5 + static_cast<std::intptr_t>(displacement);
            const auto expected = a_moduleBase + a_expectedTargetRva;
            if (target != expected) {
                a_reason = "CALL target does not match its audited RVA";
                return false;
            }
            return true;
        }

        [[nodiscard]] bool VerifyFunction(
            std::uintptr_t a_moduleBase,
            std::uint32_t a_rva,
            const std::array<std::uint8_t, 16>& a_prologue,
            std::string_view a_name,
            std::string& a_reason)
        {
            const auto address = a_moduleBase + a_rva;
            if (!IsReadable(address, a_prologue.size())) {
                a_reason = std::string(a_name) + " is not readable";
                return false;
            }
            if (std::memcmp(
                    reinterpret_cast<const void*>(address),
                    a_prologue.data(),
                    a_prologue.size()) != 0) {
                a_reason = std::string(a_name) + " prologue fingerprint mismatch";
                return false;
            }
            return true;
        }
    }

    bool VerifyWeightCallers(std::uintptr_t moduleBase) noexcept
    {
        // OG-only. Check the stack setup and each argument sequence used by
        // the audited direct CALL sites before enabling bounded reads.
        constexpr unsigned char batchSetup[]{
            0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81, 0xEC, 0xF0, 0x01, 0x00, 0x00
        };
        constexpr unsigned char batchArgs[]{
            0x48, 0x8B, 0x4F, 0x20, 0x48, 0x8D, 0x44, 0x24, 0x30, 0x4C, 0x8D, 0x8C,
            0x24, 0x10, 0x01, 0x00, 0x00, 0x48, 0x2B, 0xD0, 0x48, 0x8B, 0x07, 0x4C,
            0x8D, 0x44, 0x24, 0x30, 0x48, 0xC1, 0xFA, 0x02, 0x48, 0x89, 0x44, 0x24, 0x20
        };
        constexpr unsigned char singleSetup[]{
            0xF3, 0x0F, 0x11, 0x54, 0x24, 0x18, 0x89, 0x54, 0x24, 0x10, 0x55, 0x48, 0x83, 0xEC, 0x40
        };
        constexpr unsigned char singleArgs[]{
            0x4C, 0x8D, 0x4C, 0x24, 0x60, 0x4C, 0x8D, 0x44, 0x24, 0x58, 0xBA, 0x01,
            0x00, 0x00, 0x00, 0x48, 0x8B, 0xC8, 0x48, 0x89, 0x7C, 0x24, 0x20
        };
        const auto matches = [moduleBase](std::uintptr_t rva, auto& bytes) {
            const auto address = moduleBase + rva;
            return IsReadable(address, sizeof(bytes)) &&
                std::memcmp(reinterpret_cast<const void*>(address), bytes, sizeof(bytes)) == 0;
        };
        return matches(0x685C80, batchSetup) && matches(0x685DE9, batchArgs) &&
            matches(0x685E30, singleSetup) && matches(0x685E8B, singleArgs);
    }

    bool VerifyQualificationSites(std::uintptr_t moduleBase) noexcept
    {
        struct Fingerprint { std::uintptr_t rva; std::size_t extent; std::uint64_t expected; };
        constexpr Fingerprint regions[]{
            {0x1BC3650, 0x1B7, 0xFD480E3698EF9824ull},
            {0x1BC40C0, 0x2F9, 0x2DB3E70B582F8B40ull},
            {0x683C90, 0x170, 0x56E106C9130835A7ull},
            {0x682290, 0x38, 0x483026B38F329DCFull}
        };
        for (const auto& region : regions) {
            const auto address = moduleBase + region.rva;
            if (!IsReadable(address, region.extent)) {
                return false;
            }
            auto hash = std::uint64_t{0xCBF29CE484222325ull};
            const auto* bytes = reinterpret_cast<const unsigned char*>(address);
            for (std::size_t index = 0; index < region.extent; ++index) {
                hash = (hash ^ bytes[index]) * 0x100000001B3ull;
            }
            if (hash != region.expected) {
                return false;
            }
        }
        return true;
    }

    bool VerifyImage(
        const Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason)
    {
        if (a_profile.kind == Kind::Unsupported) {
            a_reason = "unsupported runtime profile";
            return false;
        }
        const auto function = a_moduleBase + a_profile.applyMorphsRva;
        if (!IsReadable(function, a_profile.applyMorphsPrologue.size())) {
            a_reason = "ApplyMorphs is not readable";
            return false;
        }
        if (std::memcmp(
                reinterpret_cast<const void*>(function),
                a_profile.applyMorphsPrologue.data(),
                a_profile.applyMorphsPrologue.size()) != 0) {
            a_reason = "ApplyMorphs prologue fingerprint mismatch";
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.batchCallRva,
                a_profile.applyMorphsRva,
                a_reason)) {
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.singleCallRva,
                a_profile.applyMorphsRva,
                a_reason)) {
            return false;
        }
        if (!VerifyFunction(
                a_moduleBase,
                a_profile.resetHelperRva,
                a_profile.resetHelperPrologue,
                "reset helper",
                a_reason)) {
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.resetCall1Rva,
                a_profile.resetHelperRva,
                a_reason) ||
            !VerifyCallSite(
                a_moduleBase,
                a_profile.resetCall2Rva,
                a_profile.resetHelperRva,
                a_reason)) {
            return false;
        }
        if (!VerifyFunction(
                a_moduleBase,
                a_profile.normalCommitRva,
                a_profile.normalCommitPrologue,
                "normal reset commit",
                a_reason) ||
            !VerifyFunction(
                a_moduleBase,
                a_profile.featureCommitRva,
                a_profile.featureCommitPrologue,
                "feature reset commit",
                a_reason)) {
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.normalCommitCallRva,
                a_profile.normalCommitRva,
                a_reason) ||
            !VerifyCallSite(
                a_moduleBase,
                a_profile.featureCommitCallRva,
                a_profile.featureCommitRva,
                a_reason)) {
            return false;
        }
        if (!VerifyCallSite(
                a_moduleBase,
                a_profile.headBatchCallRva,
                a_profile.headBatchWrapperRva,
                a_reason) ||
            !VerifyFunction(
                a_moduleBase,
                a_profile.headBatchWrapperRva,
                a_profile.headBatchWrapperPrologue,
                "head batch wrapper",
                a_reason)) {
            return false;
        }
        return VerifyFunction(a_moduleBase, a_profile.updateRva, kUpdatePrologue, "update loop", a_reason) &&
            VerifyCallSite(a_moduleBase, a_profile.animationUpdateCallRva, a_profile.updateRva, a_reason) &&
            VerifyCallSite(a_moduleBase, a_profile.forceResetCallRva, a_profile.updateRva, a_reason) &&
            VerifyFunction(a_moduleBase, a_profile.resolveHeadPartRva,
                a_profile.kind == Kind::Ae111240 ? kAeResolvePrologue : kOgResolvePrologue,
                "head-part morph-data resolver", a_reason) &&
            VerifyCallSite(a_moduleBase, a_profile.resolveHeadPartCallRva, a_profile.resolveHeadPartRva, a_reason);
    }
}
