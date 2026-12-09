#include "ferf/channel_catalog.h"

#include <array>

namespace ferf
{
    namespace
    {
        using C = ChannelCategory;
        using E = EvidenceLevel;

        constexpr std::array<ChannelInfo, kNativeChannelCount> kChannels{ {
            { 0, "BrowSqueeze", "BrowSqueeze", C::Brow, E::VerifiedStatic },
            { 1, "JawFwd", "JawForward", C::Jaw, E::VerifiedStatic },
            { 2, "JawOpen", "JawOpen", C::Jaw, E::VerifiedStatic },
            { 3, "LBrowOutUp", "LBrowOuterUp", C::Brow, E::VerifiedStatic },
            { 4, "LCheekUp", "LCheekUp", C::Cheek, E::VerifiedStatic },
            { 5, "LFrown", "LFrown", C::Brow, E::VerifiedStatic },
            { 6, "LJaw", "LJaw", C::Jaw, E::VerifiedStatic },
            { 7, "LLipCornerIn", "LLipCornerIn", C::Mouth, E::VerifiedStatic },
            { 8, "LLipCornerOut", "LLipCornerOut", C::Mouth, E::VerifiedStatic },
            { 9, "LLwrLidDn", "LLowerLidDown", C::Lid, E::VerifiedStatic },
            { 10, "LLwrLidUp", "LLowerLidUp", C::Lid, E::VerifiedStatic },
            { 11, "LLwrLipDn", "LLowerLipDown", C::Mouth, E::VerifiedStatic },
            { 12, "LLwrLipUp", "LLowerLipUp", C::Mouth, E::VerifiedStatic },
            { 13, "LMidBrowDn", "LMidBrowDown", C::Brow, E::VerifiedStatic },
            { 14, "LMidBrowUp", "LMidBrowUp", C::Brow, E::VerifiedStatic },
            { 15, "LNoseUp", "LNoseUp", C::Nose, E::VerifiedStatic },
            { 16, "LOutBrowDn", "LOuterBrowDown", C::Brow, E::VerifiedStatic },
            { 17, "LSmile", "LSmile", C::Mouth, E::VerifiedStatic },
            { 18, "LUprLidDn", "LUpperLidDown", C::Lid, E::VerifiedStatic },
            { 19, "LUprLidUp", "LUpperLidUp", C::Lid, E::VerifiedStatic },
            { 20, "LUprLipDn", "LUpperLipDown", C::Mouth, E::VerifiedStatic },
            { 21, "LUprLipUp", "LUpperLipUp", C::Mouth, E::VerifiedStatic },
            { 22, "LwrLipFunnel", "LowerLipFunnel", C::Mouth, E::VerifiedStatic },
            { 23, "LwrLipRollIn", "LowerLipRollIn", C::Mouth, E::VerifiedStatic },
            { 24, "LwrLipRollOut", "LowerLipRollOut", C::Mouth, E::VerifiedStatic },
            { 25, "Pucker", "Pucker", C::Mouth, E::VerifiedStatic },
            { 26, "RBrowOutUp", "RBrowOuterUp", C::Brow, E::VerifiedStatic },
            { 27, "RCheekUp", "RCheekUp", C::Cheek, E::VerifiedStatic },
            { 28, "RFrown", "RFrown", C::Brow, E::VerifiedStatic },
            { 29, "RJaw", "RJaw", C::Jaw, E::VerifiedStatic },
            { 30, "RLipCornerIn", "RLipCornerIn", C::Mouth, E::VerifiedStatic },
            { 31, "RLipCornerOut", "RLipCornerOut", C::Mouth, E::VerifiedStatic },
            { 32, "RLwrLidDn", "RLowerLidDown", C::Lid, E::VerifiedStatic },
            { 33, "RLwrLidUp", "RLowerLidUp", C::Lid, E::VerifiedStatic },
            { 34, "RLwrLipDn", "RLowerLipDown", C::Mouth, E::VerifiedStatic },
            { 35, "RLwrLipUp", "RLowerLipUp", C::Mouth, E::VerifiedStatic },
            { 36, "RMidBrowDn", "RMidBrowDown", C::Brow, E::VerifiedStatic },
            { 37, "RMidBrowUp", "RMidBrowUp", C::Brow, E::VerifiedStatic },
            { 38, "RNoseUp", "RNoseUp", C::Nose, E::VerifiedStatic },
            { 39, "ROutBrowDn", "ROuterBrowDown", C::Brow, E::VerifiedStatic },
            { 40, "RSmile", "RSmile", C::Mouth, E::VerifiedStatic },
            { 41, "RUprLidDn", "RUpperLidDown", C::Lid, E::VerifiedStatic },
            { 42, "RUprLidUp", "RUpperLidUp", C::Lid, E::VerifiedStatic },
            { 43, "RUprLipDn", "RUpperLipDown", C::Mouth, E::VerifiedStatic },
            { 44, "RUprLipUp", "RUpperLipUp", C::Mouth, E::VerifiedStatic },
            { 45, "StickyLips", "StickyLips", C::Mouth, E::VerifiedStatic },
            { 46, "UprLipFunnel", "UpperLipFunnel", C::Mouth, E::VerifiedStatic },
            { 47, "UprLipRollIn", "UpperLipRollIn", C::Mouth, E::VerifiedStatic },
            { 48, "UprLipRollOut", "UpperLipRollOut", C::Mouth, E::VerifiedStatic },
            { 49, "Tongue", "Tongue", C::Tongue, E::VerifiedStatic },
            { 50, "LookUp", "LookUp", C::Look, E::VerifiedStatic },
            { 51, "LookDown", "LookDown", C::Look, E::VerifiedStatic },
            { 52, "LookLeft", "LookLeft", C::Look, E::VerifiedStatic },
            { 53, "LookRight", "LookRight", C::Look, E::VerifiedStatic },
        } };

        static_assert(kChannels.size() == kNativeChannelCount);
        static_assert(kChannels[0].canonicalName == "BrowSqueeze");
        static_assert(kChannels[52].canonicalName == "LookLeft");
        static_assert(kChannels[53].canonicalName == "LookRight");
    }

    std::span<const ChannelInfo> GetChannelCatalog() noexcept
    {
        return kChannels;
    }

    const ChannelInfo* FindChannel(std::string_view a_name) noexcept
    {
        for (const auto& channel : kChannels) {
            if (channel.canonicalName == a_name || channel.logicalAlias == a_name) {
                return &channel;
            }
        }
        return nullptr;
    }

    const ChannelInfo* FindChannel(std::uint32_t a_index) noexcept
    {
        if (a_index >= kChannels.size()) {
            return nullptr;
        }
        return &kChannels[a_index];
    }
}
