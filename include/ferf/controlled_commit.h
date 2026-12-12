#pragma once
#include <cstdint>
#include <cmath>
#include <limits>

namespace ferf
{
    enum class ControlledState : std::uint8_t { Idle, Selected, Applied, Recovered, Failed, Interrupted };
    enum class ControlledResult : std::uint8_t {
        None, Ineligible, Warmup, BudgetUsed, Selected, AppliedExact, Failed, RecoveryExact, RecoveryFailed
    };

    inline constexpr float kControlledGain = 0.05F;
    // An experiment-only gain, not a clamp or a synthetic input. Invalid
    // input never produces a positive proxy. Native weights remain untouched.
    inline constexpr float kPersistentMaxGain = 0.25F;
    [[nodiscard]] inline float ControlledWeight(float raw, float gain = kControlledGain) noexcept
    {
        if (!std::isfinite(raw) || raw <= 0.0F || raw > 1.0F || !std::isfinite(gain) ||
            gain <= 0.0F || gain > kPersistentMaxGain) { return 0.0F; }
        return raw * gain;
    }

    enum class ControlledGate : std::uint8_t {
        None, Disabled, StickyDisabled, AlreadySubstituted, Target, Declaration,
        Reset, NativePrefix, Plan, Numeric, Route, NoPackedChange, Topology,
        Weight, Domain, Backend, Chain, Anchor, Lock, CurrentChain,
        CurrentAnchor, CurrentTopology, BindingBusy, BudgetUsed, PriorBinding,
        FinalCheck, SessionRejected, Admitted
    };

    inline constexpr unsigned kContinuousBudget = 16;
    // Serialized by bindingMutex. Bounded modes never rearm. Persistent
    // mode may rearm only after exact native recovery and fresh readiness.
    // No engine pointer is dereferenced here.
    class ControlledCommitSession
    {
    public:
        explicit ControlledCommitSession(bool continuous = false, bool persistent = false) noexcept :
            _budget(persistent ? 0 : continuous ? kContinuousBudget : 1), _persistent(persistent) {}
        [[nodiscard]] bool CanSelect() const noexcept
        {
            return (_persistent ? _selected < std::numeric_limits<unsigned>::max() : _selected < _budget) &&
                (_state == ControlledState::Idle || _state == ControlledState::Applied);
        }
        bool Select(bool admitted) noexcept
        {
            if (!admitted || !CanSelect()) { return false; }
            ++_selected;
            _state = ControlledState::Selected;
            return true;
        }
        bool Finish(bool exact) noexcept
        {
            if (_state != ControlledState::Selected) { return false; }
            _state = exact ? ControlledState::Applied : ControlledState::Failed;
            return exact;
        }
        bool Recover(bool exact) noexcept
        {
            if (_state != ControlledState::Applied) { return false; }
            _state = exact ? ControlledState::Recovered : ControlledState::Failed;
            return exact;
        }
        // Only a verified native recovery can rearm the persistent mode.
        bool Rearm(bool ready) noexcept
        {
            if (!_persistent || !ready || _state != ControlledState::Recovered) { return false; }
            _state = ControlledState::Idle;
            return true;
        }
        void Interrupt() noexcept
        {
            if (_state == ControlledState::Selected || _state == ControlledState::Applied) {
                _state = ControlledState::Interrupted;
            }
        }
        [[nodiscard]] ControlledState State() const noexcept { return _state; }
        [[nodiscard]] unsigned Selected() const noexcept { return _selected; }
        [[nodiscard]] unsigned Budget() const noexcept { return _budget; }
    private:
        ControlledState _state = ControlledState::Idle;
        unsigned _budget = 1, _selected = 0;
        bool _persistent = false;
    };
}
