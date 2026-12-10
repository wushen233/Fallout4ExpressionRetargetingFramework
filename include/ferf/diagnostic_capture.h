#pragma once

#include "ferf/diagnostic_ring.h"

#include <ostream>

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
        std::uint64_t scope = 0;
        std::uint32_t nesting = 0;
        std::uint32_t thread = 0;
        Site site{};
        bool entering = false;
        std::uintptr_t shape = 0;
        std::uintptr_t geometry = 0;
        std::uintptr_t resourceArgument = 0;
        std::uintptr_t auxiliary = 0;
        std::uint32_t count = 0;
        std::uint8_t flag = 0;
    };

    class Capture
    {
    public:
        void Start() noexcept { _active.store(true, std::memory_order_release); }
        void Stop() noexcept { _active.store(false, std::memory_order_release); }

        template<class Original>
        void Observe(TraceEvent event, Original&& original)
        {
            if (!_active.load(std::memory_order_acquire)) {
                original();
                return;
            }
            if (_nesting == 0) {
                _scope = _nextScope.fetch_add(1, std::memory_order_relaxed) + 1;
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

        bool TryExport(std::ostream& output)
        {
            std::array<TraceEvent, 256> events{};
            const auto snapshot = _ring.TryCopy(events);
            if (!snapshot) {
                return false;
            }
            output << "published," << snapshot->published << ",dropped," << snapshot->dropped
                   << ",overwritten," << snapshot->overwritten << '\n';
            output << "sequence,scope,nesting,thread,site,enter,shape,geometry,resource_arg,aux,count,flag,generation,buffer\n";
            for (const auto& event : std::span(events).first(snapshot->count)) {
                output << event.sequence << ',' << event.scope << ',' << event.nesting << ','
                       << event.thread << ',' << static_cast<unsigned>(event.site) << ','
                       << event.entering << ',' << event.shape << ',' << event.geometry << ','
                       << event.resourceArgument << ',' << event.auxiliary << ',' << event.count
                       << ',' << static_cast<unsigned>(event.flag) << ",UNKNOWN,UNKNOWN\n";
            }
            return static_cast<bool>(output);
        }

    private:
        DiagnosticRing<TraceEvent, 256> _ring;
        std::atomic_bool _active{false};
        inline static std::atomic<std::uint64_t> _nextScope{0};
        inline static thread_local std::uint64_t _scope = 0;
        inline static thread_local std::uint32_t _nesting = 0;
    };
}
