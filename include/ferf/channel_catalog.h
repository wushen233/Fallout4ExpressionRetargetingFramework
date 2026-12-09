#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace ferf
{
    inline constexpr std::uint32_t kNativeChannelCount = 54;

    enum class ChannelCategory : std::uint8_t
    {
        Brow,
        Jaw,
        Cheek,
        Mouth,
        Lid,
        Nose,
        Tongue,
        Look
    };

    enum class EvidenceLevel : std::uint8_t
    {
        Unknown,
        Historical,
        Inferred,
        VerifiedStatic,
        VerifiedOffline,
        VerifiedRuntime
    };

    struct ChannelInfo
    {
        std::uint32_t index;
        std::string_view canonicalName;
        std::string_view logicalAlias;
        ChannelCategory category;
        EvidenceLevel catalogEvidence;
    };

    [[nodiscard]] std::span<const ChannelInfo> GetChannelCatalog() noexcept;
    [[nodiscard]] const ChannelInfo* FindChannel(std::string_view a_name) noexcept;
    [[nodiscard]] const ChannelInfo* FindChannel(std::uint32_t a_index) noexcept;
}
