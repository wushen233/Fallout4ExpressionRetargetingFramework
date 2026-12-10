#pragma once

#include "ferf/diagnostic_ring.h"

#include <array>
#include <ostream>
#include <mutex>
#include <locale>
#include <vector>

namespace ferf::diagnostics
{
    enum class Site : std::uint8_t
    {
        ResetCall1, ResetCall2, NormalCommit, FeatureCommit,
        HeadBatch, BatchDispatch, SingleDispatch, AnimationUpdate, ForceResetUpdate, ResolveHeadPart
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
        std::uint32_t count = 0;
        std::uint8_t flag = 0;
        std::uint8_t nativeCount = 0;
        bool nativeSnapshot = false;
        std::array<std::uint32_t, 54> indices{};
        std::array<float, 54> weights{};
    };

    class Capture
    {
    public:
        void Start()
        {
            const std::lock_guard lock(_mutex);
            _ring.Reset();
            _state.store(static_cast<std::uint64_t>(++_lastEpoch) << 32);
        }

        void Stop()
        {
            const std::lock_guard lock(_mutex);
            const auto state = _state.exchange(0);
            if (state != 0) {
                _stoppedAttempts = static_cast<std::uint32_t>(state);
            }
        }

        template<class Original>
        void Observe(TraceEvent event, Original&& original)
        {
            const auto epoch = CurrentEpoch();
            if (epoch == 0 || (_frame && (_frame->owner != this || _frame->epoch != epoch))) {
                original();
                return;
            }

            Frame* parent = _frame;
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
            event.entering = true;
            Publish(event);
            original();
            event.entering = false;
            Publish(event);
        }

        bool TryExport(std::ostream& output, DiagnosticRing<TraceEvent, 1024>::Snapshot& snapshot,
                       std::uint64_t* epoch = nullptr)
        {
            std::vector<TraceEvent> events(1024);
            std::uint64_t captureEpoch = 0;
            {
                const std::lock_guard lock(_mutex);
                if (CurrentEpoch() != 0 || _lastEpoch == 0) {
                    return false;
                }
                const auto copy = _ring.TryCopy(events);
                if (!copy) {
                    return false;
                }
                snapshot = *copy;
                snapshot.dropped = _stoppedAttempts - snapshot.published;
                captureEpoch = _lastEpoch;
            }
            if (epoch) {
                *epoch = captureEpoch;
            }
            output.imbue(std::locale::classic());
            output << "schema,2,capture_epoch," << captureEpoch << ",published," << snapshot.published
                   << ",dropped," << snapshot.dropped << ",overwritten," << snapshot.overwritten << '\n';
            output << "sequence,event_id,scope,parent_invocation,nesting,thread,site,enter,shape,geometry,morph_data,base,resource_arg,aux,count,flag,native_snapshot,indices,weights,generation,buffer,capture_epoch,node,dispatch_geometry,head_part\n";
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
                       << ',' << event.dispatchGeometry << ',' << event.headPart << '\n';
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

        void Publish(const TraceEvent& event) noexcept
        {
            // Epoch and attempt count change together, including when Stop closes
            // admission. A delayed producer cannot charge a newer capture.
            auto state = _state.load();
            do {
                if ((state >> 32) != event.captureEpoch ||
                    static_cast<std::uint32_t>(state) == UINT32_MAX) {
                    return;
                }
            } while (!_state.compare_exchange_weak(state, state + 1));

            const std::unique_lock lock(_mutex, std::try_to_lock);
            if (lock && CurrentEpoch() == event.captureEpoch) {
                _ring.TryPush(event);
            }
        }

        std::mutex _mutex;
        DiagnosticRing<TraceEvent, 1024> _ring;
        std::atomic<std::uint64_t> _state{0};
        std::uint64_t _stoppedAttempts = 0;
        std::uint32_t _lastEpoch = 0;
        std::atomic<std::uint64_t> _nextEventId{0};
        inline static thread_local Frame* _frame = nullptr;
    };
}
