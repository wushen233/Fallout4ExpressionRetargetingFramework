#pragma once

#include <cstdint>
#include <string_view>

namespace ferf
{
    inline constexpr std::string_view kProjectName = "Fallout4ExpressionRetargetingFramework";
    inline constexpr std::string_view kPluginName = "FERF";
    inline constexpr std::uint32_t kVersionMajor = 0;
    inline constexpr std::uint32_t kVersionMinor = 1;
    inline constexpr std::uint32_t kVersionPatch = 0;
    inline constexpr std::string_view kStage = "FERF-01";

    // Packing follows REL::VersionPackInfo: major << 24 | minor << 16 | patch << 4 | build.
    inline constexpr std::uint32_t kOgRuntimeVersion = 0x010A0A30;   // 1.10.163, 1.10.163.0
    inline constexpr std::uint32_t kAeRuntimeVersion = 0x01110F00;   // 1.11.240, 1.11.240.0
}
