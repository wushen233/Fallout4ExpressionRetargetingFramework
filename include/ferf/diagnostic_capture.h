#pragma once

#include "ferf/diagnostic_ring.h"

#include <array>
#include <ostream>
#include <vector>

namespace ferf::diagnostics
{
    enum class Site : std::uint8_t
    {
        ResetCall1, ResetCall2, NormalCommit, FeatureCommit,
        HeadBatch, BatchDispatch, SingleDispatch
    };

    struct TraceEvent
    {
        std::uint64_t sequence = 0;
        std::uint64_t eventId = 0;
        std::uint64_t scope = 0;
        std::uint64_t parentScope = 0;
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
        void Start() noexcept { _active.store(true, std::memory_order_release); }
        void Stop() noexcept { _active.store(false, std::memory_order_release); }
        void SetWeightsEnabled(bool a_enabled) noexcept
        {
            _weightsEnabled.store(a_enabled, std::memory_order_release);
        }
        [[nodiscard]] bool WeightsEnabled() const noexcept
        {
            return _weightsEnabled.load(std::memory_order_acquire);
        }

        template<class Original>
        void Observe(TraceEvent event, Original&& original)
        {
            if (!_active.load(std::memory_order_acquire)) {
                original();
                return;
            }
            event.eventId = _nextEventId.fetch_add(1, std::memory_order_relaxed) + 1;
            if (_nesting == 0) {
                _scope = _nextScope.fetch_add(1, std::memory_order_relaxed) + 1;
                event.parentScope = 0;
            } else {
                event.parentScope = _scope;
            }
            event.scope = _scope;
            event.nesting = _nesting++;
            event.entering = true;
            _ring.TryPush(event);
            original();
            event.entering = false;
            _ring.TryPush(event);
            --_nesting;
        }

        bool TryExport(std::ostream& output, typename DiagnosticRing<TraceEvent, 1024>::Snapshot& a_snapshot)
        {
            std::vector<TraceEvent> events(1024);
            const auto snapshot = _ring.TryCopy(events);
            if (!snapshot) {
                return false;
            }
            a_snapshot = *snapshot;
            output << "published," << snapshot->published << ",dropped," << snapshot->dropped
                   << ",overwritten," << snapshot->overwritten << '\n';
            output << "sequence,event_id,scope,parent_scope,nesting,thread,site,enter,shape,geometry,morph_data,base,resource_arg,aux,count,flag,native_snapshot,indices,weights,generation,buffer\n";
            for (const auto& event : std::span(events).first(snapshot->count)) {
                output << event.sequence << ',' << event.eventId << ',' << event.scope << ',' << event.parentScope << ','
                       << event.nesting << ','
                       << event.thread << ',' << static_cast<unsigned>(event.site) << ','
                       << event.entering << ',' << event.shape << ',' << event.geometry << ','
                       << event.morphData << ',' << event.base << ','
                       << event.resourceArgument << ',' << event.auxiliary << ',' << event.count
                       << ',' << static_cast<unsigned>(event.flag) << ','
                       << event.nativeSnapshot << ',';
                for (std::uint8_t index = 0; index < event.nativeCount; ++index) {
                    if (index != 0) {
                        output << '|';
                    }
                    output << event.indices[index] << ':' << event.weights[index];
                }
                output << ",UNKNOWN,UNKNOWN\n";
            }
            return static_cast<bool>(output);
        }

    private:
        DiagnosticRing<TraceEvent, 1024> _ring;
        std::atomic_bool _active{false};
        std::atomic_bool _weightsEnabled{false};
        inline static std::atomic<std::uint64_t> _nextEventId{0};
        inline static std::atomic<std::uint64_t> _nextScope{0};
        inline static thread_local std::uint64_t _scope = 0;
        inline static thread_local std::uint32_t _nesting = 0;
    };
}
