#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace ferf::runtime
{
    enum class Kind
    {
        Unsupported,
        Og110163,
        Ae111240
    };

    struct Profile
    {
        Kind kind = Kind::Unsupported;
        std::string_view name;
        std::uint32_t applyMorphsRva = 0;
        std::array<std::uint8_t, 16> applyMorphsPrologue{};
        std::uint32_t batchCallRva = 0;
        std::uint32_t singleCallRva = 0;
        std::uint32_t resetHelperRva = 0;
        std::array<std::uint8_t, 16> resetHelperPrologue{};
        std::uint32_t resetCall1Rva = 0;
        std::uint32_t resetCall2Rva = 0;
        std::uint32_t normalCommitRva = 0;
        std::array<std::uint8_t, 16> normalCommitPrologue{};
        std::uint32_t featureCommitRva = 0;
        std::array<std::uint8_t, 16> featureCommitPrologue{};
        std::uint32_t normalCommitCallRva = 0;
        std::uint32_t featureCommitCallRva = 0;
        std::uint32_t headBatchCallRva = 0;
        std::uint32_t headBatchWrapperRva = 0;
        std::array<std::uint8_t, 16> headBatchWrapperPrologue{};
        std::uint32_t updateRva = 0;
        std::uint32_t animationUpdateCallRva = 0;
        std::uint32_t forceResetCallRva = 0;
        std::uint32_t resolveHeadPartCallRva = 0;
        std::uint32_t resolveHeadPartRva = 0;
    };

    [[nodiscard]] const Profile& Select(const REL::Version& a_version) noexcept;
    [[nodiscard]] bool VerifyWeightCallers(std::uintptr_t moduleBase) noexcept;
    [[nodiscard]] bool VerifyExecutorSites(std::uintptr_t moduleBase) noexcept;
    [[nodiscard]] bool VerifyOgCpuIndexLayout(std::uintptr_t moduleBase) noexcept;
    [[nodiscard]] bool VerifyOgResourceChain(std::uintptr_t moduleBase) noexcept;
    enum class EvaluatorBackend : std::uint8_t { UnknownModified, VanillaNative, VerifiedCET };
    [[nodiscard]] EvaluatorBackend IdentifyEvaluatorBackend(std::uintptr_t moduleBase) noexcept;
    [[nodiscard]] std::string_view BackendName(EvaluatorBackend backend) noexcept;

    struct QualificationResult
    {
        unsigned failed = 0;
        EvaluatorBackend backend = EvaluatorBackend::UnknownModified;
    };

    [[nodiscard]] QualificationResult VerifyQualificationSites(std::uintptr_t moduleBase, bool allowCet);
    [[nodiscard]] bool VerifyImage(
        const Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason);
}
