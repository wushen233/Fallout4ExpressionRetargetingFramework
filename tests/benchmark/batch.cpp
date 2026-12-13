#include "ferf/expression_profile.h"
#include <chrono>
#include "ferf/topology.h"
#include "ferf/resource_binding.h"
#include <cstring>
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
    for (unsigned density : {8u, 1u}) for (unsigned n : {1u, 2u, 4u, 8u, 16u, 32u, 54u}) {
        TriResource tri;
        tri.vertexCount = 4096;
        tri.topologyHash = 42;
        ExpressionProfile profile{0.25F, {}};
        std::array<float, kNativeChannelCount> weights{};
        std::array<bool, kNativeChannelCount> present{};
        for (unsigned i = 0; i < n; ++i) {
            const auto name = std::to_string(i);
            TriMorphRecord record{name, i, 0.001F, std::vector<std::uint8_t>(6 * tri.vertexCount)};
            for (unsigned j = 0; j < record.delta.size(); j += 24 * density) record.delta[j] = 100;
            tri.records.push_back(std::move(record));
            profile.edges.push_back({i, name, 1});
            weights[i] = 0.5F;
            present[i] = true;
        }
        auto cache = DeltaCache::Compile(profile, tri, 42);
        std::vector<float> native(tri.vertexCount * 3), output(native.size());
        if (!cache || !cache->Compose(cache->Evaluate(weights, present), native, output)) return 1;
        auto plan = cache->Evaluate(weights, present);
        std::vector<PackedDiff> observed;
        for (unsigned i = 0; i < n; ++i) observed.push_back(cache->Payload(i));
        std::vector<std::uint32_t> indices(4096 * 3);
        for (unsigned j = 0; j < indices.size(); ++j) indices[j] = j % tri.vertexCount;
        std::vector<std::uint8_t> bytes(indices.size() * 4);
        std::memcpy(bytes.data(), indices.data(), bytes.size());
        std::vector<std::uint64_t> a(4096), b(4096);
        ResourceChain resource{.container=1,.extra=2,.holder=3,.link=4,.middle=5,.owner=6,
            .morphData=7,.nodeResource=8,.animation=9,.status=1};
        auto current = resource;
        for (unsigned stage = 0; stage < 4; ++stage) {
            const auto before = calls;
            double checksum = 0;
            const auto start = std::chrono::steady_clock::now();
            for (unsigned k = 0; k < iterations; ++k) {
                if (!stage) {
                    weights[0] = (k + 1.F) / iterations;
                    plan = cache->Evaluate(weights, present);
                    checksum += plan.weights[0];
                } else if (stage == 3) {
                    if (!resource.SameIdentity(current) ||
                        CompareTopology(indices, bytes, 4, tri.vertexCount, a, b).status != TopologyStatus::Exact)
                        return 5;
                    for (unsigned i = 0; i < n; ++i) {
                        const auto& d = observed[i];
                        if (cache->Id(i) != tri.records[i].name || !cache->Payload(i).Matches(d.modelVertices, d.packedVertices,
                            d.runCount, d.scale, d.bytes)) return 4;
                        checksum += d.packedVertices;
                    }
                } else {
                    if (!(stage == 1 ? cache->Compose(plan, native, output) :
                        cache->Reference(plan, native, output))) return 2;
                    checksum += output[0];
                }
            }
            const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - start).count();
            const auto allocations = calls - before;
            std::printf("R12 stride=%u targets=%u stage=%u avg_ns=%lld new_calls=%zu checksum=%.6f\n",
                density, n, stage, static_cast<long long>(ns / iterations), allocations, checksum);
            if (allocations || checksum <= 0) return 3;
        }
    }
}
