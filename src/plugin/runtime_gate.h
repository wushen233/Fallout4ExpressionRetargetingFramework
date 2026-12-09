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
    };

    [[nodiscard]] const Profile& Select(const REL::Version& a_version) noexcept;
    [[nodiscard]] bool VerifyImage(
        const Profile& a_profile,
        std::uintptr_t a_moduleBase,
        std::string& a_reason);
}
