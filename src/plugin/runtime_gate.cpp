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

        // Evidence: FERF-01 native binary audit. Both profiles share the same
        // first-16-byte prologue, but the RVAs and CALL displacements differ.
        constexpr Profile kOg{
            Kind::Og110163,
            "OG 1.10.163 (1.10.163.0)",
            0x683C90,
            kApplyMorphsPrologue,
            0x685E0E,
            0x685EA2
        };

        constexpr Profile kAe{
            Kind::Ae111240,
            "AE 1.11.240 (1.11.240.0)",
            0x6E6980,
            kApplyMorphsPrologue,
            0x6E8CDB,
            0x6E8D62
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
                a_reason = "CALL target does not match the audited ApplyMorphs RVA";
                return false;
            }
            return true;
        }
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
        return true;
    }
}
