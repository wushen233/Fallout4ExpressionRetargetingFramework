#pragma once
#include "ferf/retarget_state.h"
#include "ferf/packed_diff.h"
#include <bit>
#include <cstdint>
#include <span>

namespace ferf
{
    enum class ProxyShadowStatus : std::uint8_t
    {
        NotAttempted, SkippedOmitted, SkippedZero, Prepared, Failed, PositiveNoPlan
    };

    // Native admission never depends on source presence or plan inclusion.
    [[nodiscard]] constexpr bool NativeOracleAdmitted(bool prefix, bool auxiliary,
        bool basis, bool locked, unsigned entries) noexcept
    {
        return prefix && auxiliary && basis && locked && entries == 1;
    }

    // Prepared here means eligible to calculate, not that arithmetic passed.
    [[nodiscard]] constexpr ProxyShadowStatus SelectProxyShadow(ProxyInputState input, bool plan) noexcept
    {
        switch (input) {
        case ProxyInputState::Omitted: return ProxyShadowStatus::SkippedOmitted;
        case ProxyInputState::ExplicitZero: return ProxyShadowStatus::SkippedZero;
        case ProxyInputState::Positive: return plan ? ProxyShadowStatus::Prepared : ProxyShadowStatus::PositiveNoPlan;
        }
        return ProxyShadowStatus::NotAttempted;
    }

    enum class OwnedCommitStatus : std::uint8_t
    {
        NotAttempted, Exact, InvalidContext, LockMismatch, InvalidDomain,
        ArithmeticFailed, FloatMismatch, PackedMismatch, ContextChanged,
        NativeMismatch, Prepared
    };

    struct OwnedCommitComparison
    {
        OwnedCommitStatus status = OwnedCommitStatus::NotAttempted;
        std::uint32_t changedFloat = 0, changedPacked = 0;
    };

    // All spans refer to separate FERF-owned storage. Never forwards a source
    // pointer to the engine. Compare late application to early shadow.
    [[nodiscard]] OwnedCommitComparison CompareOwnedCommit(
        std::span<const float> actualNative, std::span<const float> expectedMerged,
        std::span<float> scratch, const PackedDiff& owned, float weight) noexcept;

    // OG 6945C0 treats exponent 31 as finite, not IEEE half Inf/NaN.
    [[nodiscard]] constexpr float DecodeOgBasis(std::uint16_t h) noexcept
    {
        const auto sign = (static_cast<std::uint32_t>(h) & 0x8000u) << 16;
        auto exponent = static_cast<int>((h >> 10) & 31);
        auto mantissa = static_cast<std::uint32_t>(h & 1023);
        if (!exponent) {
            if (!mantissa) { return std::bit_cast<float>(sign); }
            exponent = 1;
            while (!(mantissa & 1024)) { mantissa <<= 1; --exponent; }
            mantissa &= 1023;
        }
        return std::bit_cast<float>(sign | (static_cast<std::uint32_t>(exponent + 112) << 23) |
            (mantissa << 13));
    }

    // Validates full run coverage and payload extent before touching output.
    // All buffers are FERF-owned, never engine memory.
    [[nodiscard]] bool ApplyOgDiff(std::span<float> xyz, std::span<const std::uint8_t> payload,
        std::uint32_t modelVertices, std::uint32_t packedVertices, std::uint32_t runs,
        float scale, float weight) noexcept;
}
