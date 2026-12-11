#pragma once
#include <cstdint>
#include <cmath>

namespace ferf
{
    enum class ControlledState : std::uint8_t { Idle, Selected, Applied, Recovered, Failed, Interrupted };
    enum class ControlledResult : std::uint8_t {
        None, Ineligible, Warmup, BudgetUsed, Selected, AppliedExact, Failed, RecoveryExact, RecoveryFailed
    };

    inline constexpr float kControlledGain = 0.05F;
    // An experiment-only gain, not a clamp or a synthetic input. Invalid
    // input never produces a positive proxy. Native weights remain untouched.
    [[nodiscard]] inline float ControlledWeight(float raw) noexcept
    {
        if (!std::isfinite(raw) || raw <= 0.0F || raw > 1.0F) { return 0.0F; }
        return raw * kControlledGain;
    }

    enum class ControlledGate : std::uint8_t {
        None, Disabled, StickyDisabled, AlreadySubstituted, Target, Declaration,
        Reset, NativePrefix, Plan, Numeric, Route, NoPackedChange, Topology,
        Weight, Domain, Backend, Chain, Anchor, Lock, CurrentChain,
        CurrentAnchor, CurrentTopology, BindingBusy, BudgetUsed, PriorBinding,
        FinalCheck, SessionRejected, Admitted
    };

    // Serialized by bindingMutex. Process-lifetime budget of one substitution;
    // reload does not rearm it. No engine pointer is dereferenced here.
    class ControlledCommitSession
    {
    public:
        bool Select(bool admitted) noexcept
        {
            if (!admitted || _state != ControlledState::Idle) { return false; }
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
        void Interrupt() noexcept
        {
            if (_state == ControlledState::Selected || _state == ControlledState::Applied) {
                _state = ControlledState::Interrupted;
            }
        }
        [[nodiscard]] ControlledState State() const noexcept { return _state; }
    private:
        ControlledState _state = ControlledState::Idle;
    };
}
