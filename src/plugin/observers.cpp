#include "pch.h"

#include "observers.h"
#include "ferf/native_snapshot.h"

namespace ferf::diagnostics
{
    namespace
    {
        Capture g_capture;
        bool g_captureWeights = false;

        void Snapshot(TraceEvent& event, const std::uint32_t* indices, const float* weights) noexcept
        {
            if (g_captureWeights) {
                ULONG_PTR low = 0;
                ULONG_PTR high = 0;
                GetCurrentThreadStackLimits(&low, &high);
                CopyNativeSnapshot(event, indices, weights, low, high);
            }
        }
        using UpdateFn = void (*)(void*, std::uint8_t);
        UpdateFn g_update = nullptr;
        using ResolveHeadPartFn = void* (*)(void*);
        ResolveHeadPartFn g_resolveHeadPart = nullptr;

        void* OnResolveHeadPart(void* shape) noexcept
        {
            void* result = nullptr;
            const TraceEvent event{ .thread = GetCurrentThreadId(), .site = Site::ResolveHeadPart,
                .shape = reinterpret_cast<std::uintptr_t>(shape) };
            g_capture.Observe(event, [&] { result = g_resolveHeadPart(shape); });
            return result;
        }

        template<Site site>
        void OnUpdate(void* node, std::uint8_t flag) noexcept
        {
            const TraceEvent event{ .thread = GetCurrentThreadId(), .site = site,
                .node = reinterpret_cast<std::uintptr_t>(node), .flag = flag };
            g_capture.Observe(event, [&] { g_update(node, flag); });
        }
        ResetHelperFn g_resetHelper = nullptr;
        NormalCommitFn g_normalCommit = nullptr;
        FeatureCommitFn g_featureCommit = nullptr;
        HeadBatchFn g_headBatch = nullptr;
        ApplyMorphsFn g_batchDispatch = nullptr;
        ApplyMorphsFn g_singleDispatch = nullptr;

        void ObserveReset(
            Site a_site,
            void* a_manager,
            void* a_shape)
        {
            TraceEvent event{ .thread = GetCurrentThreadId(), .site = a_site, .shape = reinterpret_cast<std::uintptr_t>(a_shape) };
            g_capture.Observe(event, [&] {
                g_resetHelper(a_manager, a_shape);
            });
        }

        void OnResetCall1(void* a_manager, void* a_shape) noexcept
        {
            ObserveReset(Site::ResetCall1, a_manager, a_shape);
        }

        void OnResetCall2(void* a_manager, void* a_shape) noexcept
        {
            ObserveReset(Site::ResetCall2, a_manager, a_shape);
        }

        void OnNormalCommit(void* a_geometry, const void* a_base, std::uint8_t a_flag) noexcept
        {
            TraceEvent event{ .thread = GetCurrentThreadId(), .site = Site::NormalCommit,
                .geometry = reinterpret_cast<std::uintptr_t>(a_geometry),
                .base = reinterpret_cast<std::uintptr_t>(a_base), .flag = a_flag };
            g_capture.Observe(event, [&] {
                ForwardNormalCommit(g_normalCommit, a_geometry, a_base, a_flag);
            });
        }

        void OnFeatureCommit(
            void* a_geometry,
            const void* a_base,
            const void* a_auxiliary,
            std::uint8_t a_flag) noexcept
        {
            TraceEvent event{ .thread = GetCurrentThreadId(), .site = Site::FeatureCommit,
                .geometry = reinterpret_cast<std::uintptr_t>(a_geometry),
                .base = reinterpret_cast<std::uintptr_t>(a_base),
                .auxiliary = reinterpret_cast<std::uintptr_t>(a_auxiliary), .flag = a_flag };
            g_capture.Observe(event, [&] {
                ForwardFeatureCommit(
                    g_featureCommit, a_geometry, a_base, a_auxiliary, a_flag);
            });
        }

        void OnHeadBatch(void* a_node, void* a_context) noexcept
        {
            TraceEvent event{ .thread = GetCurrentThreadId(), .site = Site::HeadBatch,
                .resourceArgument = reinterpret_cast<std::uintptr_t>(a_context),
                .node = reinterpret_cast<std::uintptr_t>(a_node) };
            g_capture.Observe(event, [&] {
                g_headBatch(a_node, a_context);
            });
        }

        void OnBatchDispatch(
            void* a_morphData,
            std::uint32_t a_count,
            std::uint32_t* a_indices,
            float* a_weights,
            void* a_geometry) noexcept
        {
            TraceEvent event{ .thread = GetCurrentThreadId(), .site = Site::BatchDispatch,
                .morphData = reinterpret_cast<std::uintptr_t>(a_morphData),
                .dispatchGeometry = reinterpret_cast<std::uintptr_t>(a_geometry), .count = a_count };
            g_capture.Observe(event, [&] {
                g_batchDispatch(a_morphData, a_count, a_indices, a_weights, a_geometry);
            }, [&](TraceEvent& entry) { Snapshot(entry, a_indices, a_weights); });
        }

        void OnSingleDispatch(
            void* a_morphData,
            std::uint32_t a_count,
            std::uint32_t* a_indices,
            float* a_weights,
            void* a_geometry) noexcept
        {
            TraceEvent event{ .thread = GetCurrentThreadId(), .site = Site::SingleDispatch,
                .morphData = reinterpret_cast<std::uintptr_t>(a_morphData),
                .dispatchGeometry = reinterpret_cast<std::uintptr_t>(a_geometry), .count = a_count };
            g_capture.Observe(event, [&] {
                g_singleDispatch(a_morphData, a_count, a_indices, a_weights, a_geometry);
            }, [&](TraceEvent& entry) { Snapshot(entry, a_indices, a_weights); });
        }
    }

    void ConfigureNativeSnapshots(bool enabled) noexcept { g_captureWeights = enabled; }

    Capture& GetCapture() noexcept
    {
        return g_capture;
    }

    void InstallObserverPointers(
        std::uintptr_t a_moduleBase,
        const runtime::Profile& a_profile) noexcept
    {
        g_resolveHeadPart = reinterpret_cast<ResolveHeadPartFn>(a_moduleBase + a_profile.resolveHeadPartRva);
        g_update = reinterpret_cast<UpdateFn>(a_moduleBase + a_profile.updateRva);
        g_resetHelper = reinterpret_cast<ResetHelperFn>(
            a_moduleBase + a_profile.resetHelperRva);
        g_normalCommit = reinterpret_cast<NormalCommitFn>(
            a_moduleBase + a_profile.normalCommitRva);
        g_featureCommit = reinterpret_cast<FeatureCommitFn>(
            a_moduleBase + a_profile.featureCommitRva);
        g_headBatch = reinterpret_cast<HeadBatchFn>(
            a_moduleBase + a_profile.headBatchWrapperRva);
        g_batchDispatch = reinterpret_cast<ApplyMorphsFn>(
            a_moduleBase + a_profile.applyMorphsRva);
        g_singleDispatch = g_batchDispatch;
    }

    std::vector<hook::CallSiteSpec> ObserverSites(
        std::uintptr_t a_moduleBase,
        const runtime::Profile& a_profile,
        bool a_includeDispatcher,
        bool a_includeReset)
    {
        std::vector<hook::CallSiteSpec> sites;
        if (a_includeDispatcher) {
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.batchCallRva,
                .target = a_moduleBase + a_profile.applyMorphsRva,
                .detour = reinterpret_cast<void*>(&OnBatchDispatch)
            });
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.singleCallRva,
                .target = a_moduleBase + a_profile.applyMorphsRva,
                .detour = reinterpret_cast<void*>(&OnSingleDispatch)
            });
        }
        if (a_includeReset) {
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.resolveHeadPartCallRva,
                .target = a_moduleBase + a_profile.resolveHeadPartRva,
                .detour = reinterpret_cast<void*>(&OnResolveHeadPart)
            });
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.animationUpdateCallRva,
                .target = a_moduleBase + a_profile.updateRva,
                .detour = reinterpret_cast<void*>(&OnUpdate<Site::AnimationUpdate>)
            });
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.forceResetCallRva,
                .target = a_moduleBase + a_profile.updateRva,
                .detour = reinterpret_cast<void*>(&OnUpdate<Site::ForceResetUpdate>)
            });
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.resetCall1Rva,
                .target = a_moduleBase + a_profile.resetHelperRva,
                .detour = reinterpret_cast<void*>(&OnResetCall1)
            });
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.resetCall2Rva,
                .target = a_moduleBase + a_profile.resetHelperRva,
                .detour = reinterpret_cast<void*>(&OnResetCall2)
            });
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.normalCommitCallRva,
                .target = a_moduleBase + a_profile.normalCommitRva,
                .detour = reinterpret_cast<void*>(&OnNormalCommit)
            });
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.featureCommitCallRva,
                .target = a_moduleBase + a_profile.featureCommitRva,
                .detour = reinterpret_cast<void*>(&OnFeatureCommit)
            });
            sites.push_back(hook::CallSiteSpec{
                .site = a_moduleBase + a_profile.headBatchCallRva,
                .target = a_moduleBase + a_profile.headBatchWrapperRva,
                .detour = reinterpret_cast<void*>(&OnHeadBatch)
            });
        }
        return sites;
    }
}
