#include "ferf/diagnostic_ring.h"

#include <thread>

namespace
{
    struct Event
    {
        std::uint64_t sequence;
        std::uint64_t value;
        std::uint64_t inverse;
    };

    bool Validate(std::span<const Event> a_events, std::uint64_t a_last)
    {
        auto expected = a_last - a_events.size() + 1;
        for (const auto& event : a_events) {
            if (event.sequence != expected++ || event.inverse != ~event.value) {
                return false;
            }
        }
        return true;
    }
}

bool TestDiagnosticRing()
{
    ferf::DiagnosticRing<Event, 16> ring;
    std::array<Event, 16> output{};
    for (std::uint64_t value = 0; value < 40; ++value) {
        if (!ring.TryPush({ 0, value, ~value })) {
            return false;
        }
    }
    const auto wrapped = ring.TryCopy(output);
    if (!wrapped || wrapped->count != 16 || wrapped->published != 40 ||
        wrapped->overwritten != 24 || wrapped->dropped != 0 || !Validate(output, 40)) {
        return false;
    }

    constexpr std::uint64_t attempts = 10000;
    constexpr std::size_t producerCount = 4;
    std::atomic_bool start{ false };
    std::atomic_bool finished{ false };
    bool exportValid = true;
    std::uint64_t exports = 0;
    std::thread reader([&] {
        do {
            if (const auto snapshot = ring.TryCopy(output)) {
                ++exports;
                exportValid &= Validate(std::span(output).first(snapshot->count), snapshot->published);
            }
            std::this_thread::yield();
        } while (!finished.load(std::memory_order_acquire));
    });
    std::array<std::thread, producerCount> producers;
    for (std::size_t producer = 0; producer < producers.size(); ++producer) {
        producers[producer] = std::thread([&, producer] {
            while (!start.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            for (std::uint64_t offset = 0; offset < attempts; ++offset) {
                const auto value = producer * attempts + offset;
                ring.TryPush({ 0, value, ~value });
            }
        });
    }
    start.store(true, std::memory_order_release);
    for (auto& producer : producers) {
        producer.join();
    }
    finished.store(true, std::memory_order_release);
    reader.join();

    const auto final = ring.TryCopy(output);
    return exportValid && exports != 0 && final && final->count == 16 &&
           final->published + final->dropped == 40 + producerCount * attempts &&
           final->overwritten == final->published - final->count &&
           Validate(output, final->published);
}
