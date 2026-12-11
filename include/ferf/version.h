#pragma once

#include <cstdint>
#include <string_view>

namespace ferf
{
    [[nodiscard]] constexpr std::uint32_t PackRuntimeVersion(
        std::uint32_t a_major,
        std::uint32_t a_minor,
        std::uint32_t a_patch,
        std::uint32_t a_build = 0) noexcept
    {
        return ((a_major & 0xFF) << 24) |
               ((a_minor & 0xFF) << 16) |
               ((a_patch & 0xFFF) << 4) |
               (a_build & 0xF);
    }

    inline constexpr std::string_view kProjectName = "Fallout4ExpressionRetargetingFramework";
    inline constexpr std::string_view kPluginName = "FERF";
    inline constexpr std::uint32_t kVersionMajor = 0;
    inline constexpr std::uint32_t kVersionMinor = 3;
    inline constexpr std::uint32_t kVersionPatch = 11;
    inline constexpr std::string_view kStage = "FERF-03C";

    // Packing follows REL::VersionPackInfo: major << 24 | minor << 16 | patch << 4 | build.
    inline constexpr std::uint32_t kOgRuntimeVersion = PackRuntimeVersion(1, 10, 163);
    inline constexpr std::uint32_t kAeRuntimeVersion = PackRuntimeVersion(1, 11, 240);

    static_assert(kOgRuntimeVersion == 0x010A0A30);
    static_assert(kAeRuntimeVersion == 0x010B0F00);
}
