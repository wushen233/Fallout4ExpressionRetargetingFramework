#include "pch.h"

#include "observers.h"

namespace ferf::diagnostics
{
    namespace
    {
        Capture g_capture;
        ResetHelperFn g_resetHelper = nullptr;
        NormalCommitFn g_normalCommit = nullptr;
        FeatureCommitFn g_featureCommit = nullptr;
        HeadBatchFn g_headBatch = nullptr;
        ApplyMorphsFn g_batchDispatch = nullptr;
        ApplyMorphsFn g_singleDispatch = nullptr;

        [[nodiscard]] bool Readable(const void* a_pointer, std::size_t a_size)
        {
            if (!a_pointer || a_size == 0) {
                return false;
            }
            MEMORY_BASIC_INFORMATION info{};
            const auto address = reinterpret_cast<std::uintptr_t>(a_pointer);
            if (VirtualQuery(a_pointer, &info, sizeof(info)) == 0 ||
                info.State != MEM_COMMIT ||
                (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
                return false;
            }
            return address + a_size <=
                reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
        }

        void CopyNativeArguments(
            TraceEvent& a_event,
            const std::uint32_t* a_indices,
            const float* a_weights,
            std::uint32_t a_count) noexcept
        {
            if (!g_capture.WeightsEnabled() || a_count == 0 || a_count > 54 ||
                !Readable(a_indices, a_count * sizeof(std::uint32_t)) ||
                !Readable(a_weights, a_count * sizeof(float))) {
                return;
            }
            a_event.nativeSnapshot = true;
            a_event.nativeCount = static_cast<std::uint8_t>(a_count);
            std::memcpy(a_event.indices.data(), a_indices, a_count * sizeof(std::uint32_t));
            std::memcpy(a_event.weights.data(), a_weights, a_count * sizeof(float));
        }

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
                .shape = reinterpret_cast<std::uintptr_t>(a_node),
                .resourceArgument = reinterpret_cast<std::uintptr_t>(a_context) };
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
                .geometry = reinterpret_cast<std::uintptr_t>(a_geometry),
                .morphData = reinterpret_cast<std::uintptr_t>(a_morphData),
                .count = a_count };
            CopyNativeArguments(event, a_indices, a_weights, a_count);
            g_capture.Observe(event, [&] {
                g_batchDispatch(a_morphData, a_count, a_indices, a_weights, a_geometry);
            });
        }

        void OnSingleDispatch(
            void* a_morphData,
            std::uint32_t a_count,
            std::uint32_t* a_indices,
            float* a_weights,
            void* a_geometry) noexcept
        {
            TraceEvent event{ .thread = GetCurrentThreadId(), .site = Site::SingleDispatch,
                .geometry = reinterpret_cast<std::uintptr_t>(a_geometry),
                .morphData = reinterpret_cast<std::uintptr_t>(a_morphData),
                .count = a_count };
            CopyNativeArguments(event, a_indices, a_weights, a_count);
            g_capture.Observe(event, [&] {
                g_singleDispatch(a_morphData, a_count, a_indices, a_weights, a_geometry);
            });
        }
    }

    Capture& GetCapture() noexcept
    {
        return g_capture;
    }

    void SetCaptureWeights(bool a_enabled) noexcept
    {
        g_capture.SetWeightsEnabled(a_enabled);
    }

    void InstallObserverPointers(
        std::uintptr_t a_moduleBase,
        const runtime::Profile& a_profile) noexcept
    {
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
