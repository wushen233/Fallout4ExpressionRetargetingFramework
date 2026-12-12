#pragma once
#include <array>
#include <cstdint>

namespace ferf
{
    // Process-local observation only: never a native handle or lifetime lease.
    struct ResourceChain
    {
        std::uintptr_t container = 0, extra = 0, holder = 0, link = 0,
            middle = 0, owner = 0, morphData = 0, nodeResource = 0, animation = 0;
        std::uint32_t refs = 0, holderLock = 0;
        std::uint8_t status = 0;
        [[nodiscard]] bool Complete() const noexcept { return status == 1; }
        [[nodiscard]] bool SameIdentity(const ResourceChain& b) const noexcept
        {
            return Complete() && b.Complete() && container == b.container && extra == b.extra &&
                holder == b.holder && link == b.link && middle == b.middle && owner == b.owner &&
                morphData == b.morphData && nodeResource == b.nodeResource && animation == b.animation;
        }
    };

    struct ObservedBinding
    {
        std::array<std::uintptr_t, 21> tokens{};
        bool operator==(const ObservedBinding&) const noexcept = default;
    };

    inline bool SameApplicationDomain(const ObservedBinding& expected, const ObservedBinding& current,
        std::uint64_t applicationEpoch, std::uint64_t updateEpoch, std::uint32_t applicationThread,
        std::uint32_t currentThread, bool blocked) noexcept
    {
        return !blocked && applicationEpoch && applicationEpoch == updateEpoch &&
            applicationThread && applicationThread == currentThread && expected == current;
    }

    // Caller serializes Observe/Invalidate; epoch is a message boundary, not
    // an engine resource generation. Identical ABA between observations is unknown.
    class BindingObservation
    {
    public:
        void Invalidate() noexcept { _valid = false; _stable = 0; }
        [[nodiscard]] bool Observe(std::uint64_t epoch, const ObservedBinding& token,
                                   bool consistent, unsigned threshold) noexcept
        {
            if (!consistent || !epoch || !threshold) {
                Invalidate();
                return false;
            }
            if (!_valid || _epoch != epoch || _token != token) {
                ++_serial;
                _epoch = epoch;
                _token = token;
                _stable = 1;
                _valid = true;
            } else if (_stable < threshold) {
                ++_stable;
            }
            return _stable >= threshold;
        }
        [[nodiscard]] bool Matches(std::uint64_t epoch, const ObservedBinding& token,
                                   unsigned threshold) const noexcept
        {
            return _valid && epoch && _epoch == epoch && _token == token && threshold && _stable >= threshold;
        }
        [[nodiscard]] unsigned Stable() const noexcept { return _stable; }
        [[nodiscard]] std::uint64_t Serial() const noexcept { return _serial; }
    private:
        bool _valid = false;
        unsigned _stable = 0;
        std::uint64_t _epoch = 0, _serial = 0;
        ObservedBinding _token{};
    };
}
