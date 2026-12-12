#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>

namespace ferf
{
    template<class Event, std::size_t Capacity>
    class DiagnosticRing
    {
        static_assert(Capacity > 0);
        static_assert(std::is_trivial_v<Event> || std::is_trivially_copyable_v<Event>);

    public:
        struct Snapshot
        {
            std::size_t count;
            std::uint64_t published;
            std::uint64_t dropped;
            std::uint64_t overwritten;
        };

        // Caller must exclude all simultaneous readers and writers.
        void Reset() noexcept
        {
            _published = 0;
            _dropped.store(0, std::memory_order_relaxed);
        }

        bool TryPush(Event a_event) noexcept
        {
            if (_lock.test_and_set(std::memory_order_acquire)) {
                _dropped.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
            a_event.sequence = _published + 1;
            _events[_published % Capacity] = a_event;
            ++_published;
            _lock.clear(std::memory_order_release);
            return true;
        }

        [[nodiscard]] std::optional<Snapshot> TryCopy(std::span<Event> a_output) noexcept
        {
            if (_lock.test_and_set(std::memory_order_acquire)) {
                return std::nullopt;
            }
            const auto available = std::min<std::uint64_t>(_published, Capacity);
            const auto count = std::min<std::size_t>(available, a_output.size());
            const auto first = _published - count;
            for (std::size_t index = 0; index < count; ++index) {
                a_output[index] = _events[(first + index) % Capacity];
            }
            const Snapshot snapshot{
                count, _published, _dropped.load(std::memory_order_relaxed),
                _published - available
            };
            _lock.clear(std::memory_order_release);
            return snapshot;
        }

    private:
        std::atomic_flag _lock{};
        std::atomic<std::uint64_t> _dropped{ 0 };
        std::uint64_t _published = 0;
        std::array<Event, Capacity> _events{};
    };
}
