#include "ferf/observer_abi.h"

namespace
{
    struct Arguments
    {
        void* geometry;
        const void* base;
        const void* auxiliary;
        std::uint8_t flag;
        unsigned calls;
    };

    Arguments observed{};

    __declspec(noinline) void Normal(void* geometry, const void* base, std::uint8_t flag)
    {
        observed = { geometry, base, nullptr, flag, observed.calls + 1 };
    }

    __declspec(noinline) void Feature(void* geometry, const void* base,
        const void* auxiliary, std::uint8_t flag)
    {
        observed = { geometry, base, auxiliary, flag, observed.calls + 1 };
    }
}

bool TestObserverAbi()
{
    int geometry{}, base{}, auxiliary{};
    observed = {};
    ferf::diagnostics::NormalCommitFn volatile normal = &Normal;
    ferf::diagnostics::FeatureCommitFn volatile feature = &Feature;
    ferf::diagnostics::ForwardNormalCommit(normal, &geometry, &base, 0x85);
    const bool normalPassed = observed.calls == 1 && observed.geometry == &geometry &&
        observed.base == &base && observed.auxiliary == nullptr && observed.flag == 0x85;
    ferf::diagnostics::ForwardFeatureCommit(feature, &geometry, &base, &auxiliary, 0xA7);
    return normalPassed && observed.calls == 2 && observed.geometry == &geometry &&
        observed.base == &base && observed.auxiliary == &auxiliary && observed.flag == 0xA7;
}
