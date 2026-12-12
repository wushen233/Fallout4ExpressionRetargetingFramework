#include "ferf/expression_profile.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>

static thread_local std::size_t calls;
void* operator new(std::size_t size)
{
    ++calls;
    if (auto* p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

int main()
{
    using namespace ferf;
    constexpr unsigned iterations = 512;
    for (unsigned n : {1u, 2u, 4u, 8u, 16u, 32u, 54u}) {
        TriResource tri;
        tri.vertexCount = 4096;
        tri.topologyHash = 42;
        ExpressionProfile profile{0.25F, {}};
        std::array<float, kNativeChannelCount> weights{};
        std::array<bool, kNativeChannelCount> present{};
        for (unsigned i = 0; i < n; ++i) {
            const auto name = std::to_string(i);
            TriMorphRecord record{name, i, 0.001F, std::vector<std::uint8_t>(6 * tri.vertexCount)};
            for (unsigned j = 0; j < record.delta.size(); j += 24 * 8) record.delta[j] = 100;
            tri.records.push_back(std::move(record));
            profile.edges.push_back({i, name, 1});
            weights[i] = 0.5F;
            present[i] = true;
        }
        auto cache = DeltaCache::Compile(profile, tri, 42);
        std::vector<float> native(tri.vertexCount * 3), output(native.size());
        if (!cache || !cache->Compose(cache->Evaluate(weights, present), native, output)) return 1;
        const auto before = calls;
        const auto start = std::chrono::steady_clock::now();
        double checksum = 0;
        for (unsigned k = 0; k < iterations; ++k) {
            weights[0] = (k + 1.F) / iterations;
            if (!cache->Compose(cache->Evaluate(weights, present), native, output)) return 2;
            checksum += output[0];
        }
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start).count();
        const auto allocations = calls - before;
        std::printf("FERF bench targets=%u avg_ns=%lld new_calls=%zu checksum=%.6f\n",
            n, static_cast<long long>(ns / iterations), allocations, checksum);
        if (allocations || checksum <= 0) return 3;
    }
}
