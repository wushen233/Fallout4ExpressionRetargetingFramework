#pragma once

#include "ferf/diagnostic_ring.h"

#include <array>
#include <chrono>
#include <iomanip>
#include <limits>
#include <ostream>
#include <mutex>
#include <locale>
#include <vector>

namespace ferf::diagnostics
{
    enum class Site : std::uint8_t
    {
        ResetCall1, ResetCall2, NormalCommit, FeatureCommit,
        HeadBatch, BatchDispatch, SingleDispatch, AnimationUpdate, ForceResetUpdate, ResolveHeadPart, GeometryEvaluator, BasisX, BasisY, BasisZ, RetargetDecode, RetargetPlan, TargetUpdate, TargetPart, TopologyBuffer, TopologyCompare, DeclaredHeadPart, ResourceChain, LifetimeBinding, NumericFloat, NumericPacked, NumericSummary, OwnedCommit, ControlledCommit, ControlledAdmission, ContinuousSession
    };

    enum class SnapshotStatus : std::uint8_t
    {
        Disabled, Available, EmptyInput, InvalidCount, InvalidStack, InvalidIndex, Nonfinite, Filtered
    };

    struct TraceEvent
    {
        std::uint64_t sequence = 0;
        std::uint64_t captureEpoch = 0;
        std::uint64_t eventId = 0;
        std::uint64_t scope = 0;
        std::uint64_t parentInvocation = 0;
        std::uint32_t nesting = 0;
        std::uint32_t thread = 0;
        Site site{};
        bool entering = false;
        std::uintptr_t shape = 0;
        std::uintptr_t geometry = 0;
        std::uintptr_t morphData = 0;
        std::uintptr_t base = 0;
        std::uintptr_t resourceArgument = 0;
        std::uintptr_t auxiliary = 0;
        std::uintptr_t node = 0;
        std::uintptr_t dispatchGeometry = 0;
        std::uint64_t headPart = 0;
        std::uint32_t scopeSize = 0;
        std::uint32_t count = 0;
        std::uint8_t flag = 0;
        std::uint8_t nativeCount = 0;
        bool nativeSnapshot = false;
        SnapshotStatus snapshotStatus = SnapshotStatus::Disabled;
        std::array<std::uint32_t, 54> indices{};
        std::array<float, 54> weights{};
    };

    class Capture
    {
    public:
        static constexpr std::size_t kScopeCapacity = 512;
        static constexpr std::size_t kCapacity = 8192;
        struct Policy
        {
            std::chrono::milliseconds duration{500};
            std::uintptr_t geometry = 0;
            std::size_t capacity = kCapacity;
        };
        struct Snapshot
        {
            std::size_t count = 0;
            std::uint64_t published = 0;
            std::uint64_t dropped = 0;
            std::uint64_t overwritten = 0;
            std::uint64_t lostScopes = 0;
            std::uint64_t filteredEvents = 0;
            std::uint64_t capacityOmittedEvents = 0;
            bool full = false;
        };

        void Start() { Start(Policy{}); }

        void Start(Policy policy)
        {
            const std::lock_guard lock(_mutex);
            _state.store(0);
            _snapshot = {};
            _capacity = std::min(policy.capacity, kCapacity);
            _geometry.store(policy.geometry);
            _deadline.store((Clock::now() + policy.duration).time_since_epoch().count());
            _full.store(false);
            _state.store(static_cast<std::uint64_t>(++_lastEpoch) << 32);
        }

        void Stop()
        {
            const std::lock_guard lock(_mutex);
            const auto state = _state.exchange(0);
            if (state != 0) {
                _snapshot.lostScopes = static_cast<std::uint32_t>(state);
            }
        }

        [[nodiscard]] std::uint64_t ActiveFrameEpoch() const noexcept
        {
            return HasActiveFrame() ? _frame->epoch : 0;
        }

        bool HasActiveFrame() const noexcept
        {
            return _frame && _frame->owner == this && _frame->epoch == CurrentEpoch();
        }

        template<class Factory, class Original, class... Extras>
        void ObserveLazy(Factory factory, Original original, Extras... extras)
        {
            if (!CurrentEpoch()) { original(); return; }
            Observe(factory(), original, extras...);
        }

        template<class Original, class Enrich = void (*)(TraceEvent&), class Finish = void (*)(TraceEvent&)>
        void Observe(TraceEvent event, Original&& original, Enrich enrich = +[](TraceEvent&) {},
                     Finish finish = +[](TraceEvent&) {})
        {
            const auto epoch = CurrentEpoch();
            if (epoch == 0 || (_frame && (_frame->owner != this || _frame->epoch != epoch))) {
                original();
                return;
            }

            Frame* parent = _frame;
            if (!parent) {
                if (_full.load() || Clock::now().time_since_epoch().count() >= _deadline.load()) {
                    original();
                    return;
                }
                _pending.count = 0;
                _pending.attempted = 0;
                _pending.filter = _geometry.load();
                _pending.matched = _pending.filter == 0;
            }
            event.captureEpoch = epoch;
            event.eventId = _nextEventId.fetch_add(1, std::memory_order_relaxed) + 1;
            event.parentInvocation = parent ? parent->invocation : 0;
            event.scope = parent ? parent->scope : event.eventId;
            event.nesting = parent ? parent->depth + 1 : 0;
            const bool update = event.site == Site::AnimationUpdate || event.site == Site::ForceResetUpdate;
            Frame frame{this, epoch, event.eventId, event.scope, event.nesting};
            if (update) {
                frame.update = &frame;
            } else if (parent && parent->update && event.site != Site::SingleDispatch) {
                frame.update = parent->update;
                if (event.site == Site::ResolveHeadPart && parent == frame.update) {
                    frame.update->headPart = event.eventId;
                }
                event.headPart = frame.update->headPart;
            }
            const RestoreFrame restore{parent};
            _frame = &frame;
            if (event.dispatchGeometry != 0 && event.dispatchGeometry == _pending.filter) {
                _pending.matched = true;
            }
            if (_pending.matched || _pending.filter == 0) {
                enrich(event);
            } else if (event.site == Site::BatchDispatch || event.site == Site::SingleDispatch) {
                event.snapshotStatus = SnapshotStatus::Filtered;
            }
            event.entering = true;
            Append(event);
            original();
            event.entering = false;
            event.nativeSnapshot = false;
            event.nativeCount = 0;
            event.snapshotStatus = SnapshotStatus::Disabled;
            finish(event);
            Append(event);
            if (!parent) {
                Publish(epoch);
            }
        }

        bool TryExport(std::ostream& output, Snapshot& snapshot, std::uint64_t* epoch = nullptr)
        {
            std::vector<TraceEvent> events;
            std::uint64_t captureEpoch = 0;
            {
                const std::lock_guard lock(_mutex);
                if (CurrentEpoch() != 0 || _lastEpoch == 0) {
                    return false;
                }
                snapshot = _snapshot;
                events.assign(_events.begin(), _events.begin() + snapshot.count);
                captureEpoch = _lastEpoch;
            }
            if (epoch) {
                *epoch = captureEpoch;
            }
            output.imbue(std::locale::classic());
            output << std::setprecision(std::numeric_limits<float>::max_digits10);
            output << "schema,3,capture_epoch," << captureEpoch << ",published," << snapshot.published
                   << ",dropped,0,overwritten,0,lost_scopes," << snapshot.lostScopes
                   << ",filtered_events," << snapshot.filteredEvents
                   << ",capacity_omitted_events," << snapshot.capacityOmittedEvents
                   << ",full," << snapshot.full << '\n';
            output << "sequence,event_id,scope,parent_invocation,nesting,thread,site,enter,shape,geometry,morph_data,base,resource_arg,aux,count,flag,native_snapshot,indices,weights,generation,buffer,capture_epoch,node,dispatch_geometry,head_part,snapshot_status,scope_size\n";
            for (const auto& event : std::span(events).first(snapshot.count)) {
                output << event.sequence << ',' << event.eventId << ',' << event.scope << ',' << event.parentInvocation << ','
                       << event.nesting << ','
                       << event.thread << ',' << static_cast<unsigned>(event.site) << ','
                       << event.entering << ',' << event.shape << ',' << event.geometry << ','
                       << event.morphData << ',' << event.base << ','
                       << event.resourceArgument << ',' << event.auxiliary << ',' << event.count
                       << ',' << static_cast<unsigned>(event.flag) << ','
                       << event.nativeSnapshot << ',';
                for (std::size_t index = 0; index < std::min<std::size_t>(event.nativeCount, event.indices.size()); ++index) {
                    if (index != 0) {
                        output << '|';
                    }
                    output << event.indices[index];
                }
                output << ',';
                for (std::size_t index = 0; index < std::min<std::size_t>(event.nativeCount, event.weights.size()); ++index) {
                    if (index != 0) {
                        output << '|';
                    }
                    output << event.weights[index];
                }
                output << ",UNKNOWN,UNKNOWN," << event.captureEpoch << ',' << event.node
                       << ',' << event.dispatchGeometry << ',' << event.headPart
                       << ',' << static_cast<unsigned>(event.snapshotStatus) << ',' << event.scopeSize << '\n';
            }
            return static_cast<bool>(output);
        }

    private:
        struct Frame
        {
            const Capture* owner;
            std::uint64_t epoch;
            std::uint64_t invocation;
            std::uint64_t scope;
            std::uint32_t depth;
            Frame* update = nullptr;
            std::uint64_t headPart = 0;
        };

        struct RestoreFrame
        {
            Frame* parent;
            ~RestoreFrame() { _frame = parent; }
        };

        [[nodiscard]] std::uint64_t CurrentEpoch() const noexcept
        {
            return _state.load() >> 32;
        }

        using Clock = std::chrono::steady_clock;

        struct Pending
        {
            std::array<TraceEvent, kScopeCapacity> events;
            std::size_t count;
            std::size_t attempted;
            std::uintptr_t filter;
            bool matched;
        };

        static void Append(const TraceEvent& event) noexcept
        {
            ++_pending.attempted;
            if (_pending.count < kScopeCapacity) {
                _pending.events[_pending.count++] = event;
            }
        }

        void CountLostScope(std::uint64_t epoch) noexcept
        {
            auto state = _state.load();
            while ((state >> 32) == epoch && static_cast<std::uint32_t>(state) != UINT32_MAX &&
                   !_state.compare_exchange_weak(state, state + 1)) {
            }
        }

        void Publish(std::uint64_t epoch) noexcept
        {
            const std::unique_lock lock(_mutex, std::try_to_lock);
            if (!lock) {
                CountLostScope(epoch);
                return;
            }
            if (CurrentEpoch() != epoch) {
                return;
            }
            if (_pending.attempted > kScopeCapacity) {
                CountLostScope(epoch);
                return;
            }
            if (!_pending.matched) {
                _snapshot.filteredEvents += _pending.count;
                return;
            }
            if (_snapshot.full || _pending.count > _capacity - _snapshot.count) {
                _snapshot.capacityOmittedEvents += _pending.count;
                _snapshot.full = true;
                _full.store(true);
                return;
            }
            for (std::size_t index = 0; index < _pending.count; ++index) {
                auto& event = _pending.events[index];
                event.scopeSize = static_cast<std::uint32_t>(_pending.count);
                event.sequence = ++_snapshot.published;
                _events[_snapshot.count++] = event;
            }
            if (_snapshot.count == _capacity) {
                _snapshot.full = true;
                _full.store(true);
            }
        }

        std::mutex _mutex;
        std::array<TraceEvent, kCapacity> _events{};
        Snapshot _snapshot;
        std::size_t _capacity = kCapacity;
        std::atomic<std::uint64_t> _state{0};
        std::atomic<Clock::rep> _deadline{0};
        std::atomic<std::uintptr_t> _geometry{0};
        std::atomic_bool _full{false};
        std::uint32_t _lastEpoch = 0;
        std::atomic<std::uint64_t> _nextEventId{0};
        static thread_local Pending _pending;
        inline static thread_local Frame* _frame = nullptr;
    };

    inline thread_local Capture::Pending Capture::_pending{};
}
