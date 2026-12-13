#pragma once

#include <cstdint>

namespace ferf::diagnostics
{
    using ResetHelperFn = void (*)(void*, void*);
    using HeadBatchFn = void (*)(void*, void*);
    using ApplyMorphsFn = void (*)(void*, std::uint32_t, std::uint32_t*, float*, void*);
    using NormalCommitFn = void (*)(void*, const void*, std::uint8_t);
    using FeatureCommitFn = void (*)(void*, const void*, const void*, std::uint8_t);

    inline void ForwardNormalCommit(NormalCommitFn original, void* geometry,
        const void* base, std::uint8_t flag)
    {
        original(geometry, base, flag);
    }

    inline void ForwardFeatureCommit(FeatureCommitFn original, void* geometry,
        const void* base, const void* auxiliary, std::uint8_t flag)
    {
        original(geometry, base, auxiliary, flag);
    }
}
