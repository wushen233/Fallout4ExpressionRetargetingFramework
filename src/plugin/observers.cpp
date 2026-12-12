#include "pch.h"
#include <chrono>

#include "observers.h"
#include "ferf/native_snapshot.h"
#include "ferf/packed_basis.h"
#include "retarget_executor.h"

namespace ferf::diagnostics
{
    namespace
    {
        Capture g_capture;
        bool g_captureWeights = false;

        using EvaluatorFn = void (*)(std::uint32_t, const void*, const void*, const float*, void*);
        using BasisWriterFn = void* (*)(void*, std::size_t, const void*, std::size_t, std::size_t);
        using DynamicCopyFn = void (*)(void*, void*, std::uint32_t, std::uint32_t);
        std::uintptr_t g_moduleBase = 0;
        runtime::EvaluatorBackend g_expectedBackend = runtime::EvaluatorBackend::UnknownModified;
        EvaluatorFn g_evaluator = nullptr;
        BasisWriterFn g_basisWriter = nullptr;
        DynamicCopyFn g_dynamicCopy = nullptr;

        void OnEvaluator(std::uint32_t count, const void* records, const void* auxiliary,
                         const float* weights, void* geometry) noexcept
        {
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = Site::GeometryEvaluator,
                .base = reinterpret_cast<std::uintptr_t>(weights),
                .resourceArgument = reinterpret_cast<std::uintptr_t>(records),
                .auxiliary = reinterpret_cast<std::uintptr_t>(auxiliary),
                .dispatchGeometry = reinterpret_cast<std::uintptr_t>(geometry), .count = count }; };
            g_capture.ObserveLazy(event, [&] {
                    if (!retarget::TryEvaluator(
                            count, records, auxiliary, weights, geometry, g_evaluator)) {
                        g_evaluator(count, records, auxiliary, weights, geometry);
                    }
                },
                [&](TraceEvent& entry) {
                    const auto backend = runtime::IdentifyEvaluatorBackend(g_moduleBase);
                    if (backend != g_expectedBackend || backend == runtime::EvaluatorBackend::UnknownModified) {
                        entry.node = 3;
                        return;
                    }
                    entry.node = static_cast<unsigned>(backend);
                    // The audited caller initializes one pointer slot per input.
                    // Each resolved record consumes at most one slot from that prefix.
                    if (!auxiliary || count == 0 || count > kNativeChannelCount) {
                        return;
                    }
                    const auto* slots = static_cast<const std::uintptr_t*>(auxiliary);
                    for (std::uint32_t index = 0; index < count; ++index) {
                        entry.shape += slots[index] != 0;
                    }
                    entry.flag = 1;
                });
        }

        template<Site site>
        void* OnBasisWriter(void* destination, std::size_t destinationStride, const void* source,
                            std::size_t sourceStride, std::size_t count) noexcept
        {
            void* result = nullptr;
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = site,
                .base = reinterpret_cast<std::uintptr_t>(source),
                .resourceArgument = destinationStride,
                .dispatchGeometry = reinterpret_cast<std::uintptr_t>(destination),
                .count = static_cast<std::uint32_t>(count) }; };
            bool sampled = false;
            std::uint16_t expected = 0;
            g_capture.ObserveLazy(event, [&] {
                result = g_basisWriter(destination, destinationStride, source, sourceStride, count);
            }, [&](TraceEvent&) {
                if (!source || !destination || count == 0 || count > UINT16_MAX ||
                    sourceStride != 12 || destinationStride < 8 || destinationStride > 60 ||
                    destinationStride % 4 != 0) {
                    return;
                }
                float sample = 0;
                std::memcpy(&sample, source, sizeof(sample));
                if (std::isfinite(sample)) {
                    expected = PackOgBasis(sample);
                    sampled = true;
                }
            }, [&](TraceEvent& exit) {
                if (sampled) {
                    std::uint16_t actual = 0;
                    std::memcpy(&actual, destination, sizeof(actual));
                    exit.flag = 1;
                    exit.shape = expected;
                    exit.geometry = actual;
                }
            });
            constexpr std::array<unsigned, 3> axis{ { 0, 1, 2 } };
            retarget::OnBasisWriter(
                axis[static_cast<std::size_t>(site) - static_cast<std::size_t>(Site::BasisX)],
                destination, destinationStride, source, sourceStride, count);
            return result;
        }

        void OnDynamicCopy(void* a_source, void* a_destination, std::uint32_t a_count, std::uint32_t a_stride) noexcept
        {
            // Runtime basis observation must execute even without a trace frame.
            TraceEvent entry{.thread = GetCurrentThreadId(), .site = Site::RetargetDecode,
                .base = reinterpret_cast<std::uintptr_t>(a_source), .resourceArgument = a_stride,
                .count = a_count};
            entry.flag = retarget::OnDynamicCopy(a_source, a_destination, a_count, a_stride, entry);
            g_capture.Observe(entry, [&] {
                g_dynamicCopy(a_source, a_destination, a_count, a_stride);
                retarget::OnDecoded(a_destination, a_count);
            });
        }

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
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = Site::ResolveHeadPart,
                .shape = reinterpret_cast<std::uintptr_t>(shape) }; };
            g_capture.ObserveLazy(event, [&] {
                TraceEvent witness{.thread = GetCurrentThreadId()};
                const bool described = (g_capture.HasActiveFrame() || retarget::GetStatus().continuousObservation) && retarget::BeginPart(shape, witness);
                result = g_resolveHeadPart(shape);
                if (described) {
                    retarget::EndPart(result);
                    witness.morphData = reinterpret_cast<std::uintptr_t>(result);
                    if (g_capture.HasActiveFrame()) g_capture.Observe(witness, [] {});
                }
            }, [](TraceEvent&) {}, [&](TraceEvent& exit) {
                exit.morphData = reinterpret_cast<std::uintptr_t>(result);
            });
            return result;
        }

        template<Site site>
        void OnUpdate(void* node, std::uint8_t flag) noexcept
        {
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = site,
                .node = reinterpret_cast<std::uintptr_t>(node), .flag = flag }; };
            g_capture.ObserveLazy(event, [&] {
                const bool admitted = g_capture.HasActiveFrame() || retarget::NeedsRuntimeUpdate(node);
                if (admitted) {
                    TraceEvent witness{.thread = GetCurrentThreadId()};
                    if (retarget::BeginUpdate(node, g_capture.ActiveFrameEpoch(), witness)) {
                        if (g_capture.HasActiveFrame()) g_capture.Observe(witness, [] {});
                    }
                }
                if (!admitted) { retarget::OnUnobservedUpdate(node); }
                g_update(node, flag);
                if (admitted) { retarget::EndUpdate(); }
            });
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
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = a_site, .shape = reinterpret_cast<std::uintptr_t>(a_shape) }; };
            g_capture.ObserveLazy(event, [&] {
                retarget::OnReset(a_shape);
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
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = Site::NormalCommit,
                .geometry = reinterpret_cast<std::uintptr_t>(a_geometry),
                .base = reinterpret_cast<std::uintptr_t>(a_base), .flag = a_flag }; };
            g_capture.ObserveLazy(event, [&] {
                retarget::OnCommitBegin(a_geometry);
                ForwardNormalCommit(g_normalCommit, a_geometry, a_base, a_flag);
                retarget::OnCommitReturn(a_geometry);
            });
        }

        void OnFeatureCommit(
            void* a_geometry,
            const void* a_base,
            const void* a_auxiliary,
            std::uint8_t a_flag) noexcept
        {
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = Site::FeatureCommit,
                .geometry = reinterpret_cast<std::uintptr_t>(a_geometry),
                .base = reinterpret_cast<std::uintptr_t>(a_base),
                .auxiliary = reinterpret_cast<std::uintptr_t>(a_auxiliary), .flag = a_flag }; };
            g_capture.ObserveLazy(event, [&] {
                retarget::OnCommitBegin(a_geometry);
                ForwardFeatureCommit(
                    g_featureCommit, a_geometry, a_base, a_auxiliary, a_flag);
                retarget::OnCommitReturn(a_geometry);
            });
        }

        // These two call sites are inside the native evaluator's outer geometry
        // lock. Preserve original ABI and forward exactly once.
        template<class Forward>
        void ObserveNumericCommit(void* geometry, const void* xyz, std::uint8_t flag, bool feature, Forward&& forward) noexcept
        {
            TraceEvent before{.thread = GetCurrentThreadId()};
            const bool sampled = (g_capture.HasActiveFrame() || retarget::GetStatus().continuousObservation) && retarget::BeginNumericCommit(geometry, xyz, flag, feature, before);
            if (sampled && g_capture.HasActiveFrame()) { g_capture.Observe(before, [] {}); }
            const auto* selected = sampled && (g_capture.HasActiveFrame() || retarget::GetStatus().continuousObservation) ? retarget::SelectControlledCommit(geometry, xyz) : xyz;
            if (!sampled) { forward(selected); return; }
            const auto start = std::chrono::steady_clock::now();
            forward(selected);
            retarget::RecordNativeCommit(std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - start).count());
            if (sampled) {
                TraceEvent after{.thread = GetCurrentThreadId()};
                retarget::EndNumericCommit(geometry, after);
                if (g_capture.HasActiveFrame()) g_capture.Observe(after, [] {});
            }
        }

        void OnEvaluatorNormalCommit(void* geometry, const void* xyz, std::uint8_t flag) noexcept
        {
            ObserveNumericCommit(geometry, xyz, flag, false, [&](const void* selected) { ForwardNormalCommit(g_normalCommit, geometry, selected, flag); });
        }

        void OnEvaluatorFeatureCommit(void* geometry, const void* xyz, const void* aux, std::uint8_t flag) noexcept
        {
            ObserveNumericCommit(geometry, xyz, flag, true, [&](const void* selected) { ForwardFeatureCommit(g_featureCommit, geometry, selected, aux, flag); });
        }

        void OnHeadBatch(void* a_node, void* a_context) noexcept
        {
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = Site::HeadBatch,
                .resourceArgument = reinterpret_cast<std::uintptr_t>(a_context),
                .node = reinterpret_cast<std::uintptr_t>(a_node) }; };
            g_capture.ObserveLazy(event, [&] {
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
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = Site::BatchDispatch,
                .morphData = reinterpret_cast<std::uintptr_t>(a_morphData),
                .dispatchGeometry = reinterpret_cast<std::uintptr_t>(a_geometry), .count = a_count }; };
            g_capture.ObserveLazy(event, [&] {
                retarget::BeginDispatch(a_morphData, a_count, a_indices, a_weights, a_geometry);
                g_batchDispatch(a_morphData, a_count, a_indices, a_weights, a_geometry);
                if (!g_capture.HasActiveFrame()) {
                    retarget::EndUntracedDispatch();
                    return;
                }
                TraceEvent witness{.thread = GetCurrentThreadId()};
                TraceEvent topology{.thread = GetCurrentThreadId()}, comparison{.thread = GetCurrentThreadId()};
                std::array<TraceEvent, 11> lifetime{};
                if (retarget::EndDispatch(witness, topology, comparison, lifetime)) {
                    g_capture.Observe(topology, [] {});
                    g_capture.Observe(comparison, [] {});
                    for (auto& e : lifetime) {
                        e.thread = GetCurrentThreadId();
                        g_capture.Observe(e, [] {});
                    }
                    if (g_capture.HasActiveFrame()) g_capture.Observe(witness, [] {});
                }
            }, [&](TraceEvent& entry) { Snapshot(entry, a_indices, a_weights); });
        }

        void OnSingleDispatch(
            void* a_morphData,
            std::uint32_t a_count,
            std::uint32_t* a_indices,
            float* a_weights,
            void* a_geometry) noexcept
        {
            const auto event = [&] { return TraceEvent{ .thread = GetCurrentThreadId(), .site = Site::SingleDispatch,
                .morphData = reinterpret_cast<std::uintptr_t>(a_morphData),
                .dispatchGeometry = reinterpret_cast<std::uintptr_t>(a_geometry), .count = a_count }; };
            g_capture.ObserveLazy(event, [&] {
                g_singleDispatch(a_morphData, a_count, a_indices, a_weights, a_geometry);
            }, [&](TraceEvent& entry) { Snapshot(entry, a_indices, a_weights); });
        }
    }

    void SetEvaluatorBackend(runtime::EvaluatorBackend backend) noexcept { g_expectedBackend = backend; }

    void ConfigureNativeSnapshots(bool enabled) noexcept { g_captureWeights = enabled; }

    Capture& GetCapture() noexcept
    {
        return g_capture;
    }

    void InstallObserverPointers(
        std::uintptr_t a_moduleBase,
        const runtime::Profile& a_profile) noexcept
    {
        g_moduleBase = a_moduleBase;
        g_evaluator = reinterpret_cast<EvaluatorFn>(a_moduleBase + 0x682290);
        g_basisWriter = reinterpret_cast<BasisWriterFn>(a_moduleBase + 0x1BC40C0);
        g_dynamicCopy = reinterpret_cast<DynamicCopyFn>(a_moduleBase + 0x1D27930);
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
        bool a_includeReset, bool qualification, bool executor)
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
        if (qualification) {
            sites.push_back({a_moduleBase + 0x683DFB, a_moduleBase + 0x682290,
                reinterpret_cast<void*>(&OnEvaluator)});
            sites.push_back({a_moduleBase + 0x1BC3708, a_moduleBase + 0x1BC40C0,
                reinterpret_cast<void*>(&OnBasisWriter<Site::BasisX>)});
            sites.push_back({a_moduleBase + 0x1BC372B, a_moduleBase + 0x1BC40C0,
                reinterpret_cast<void*>(&OnBasisWriter<Site::BasisY>)});
            sites.push_back({a_moduleBase + 0x1BC374E, a_moduleBase + 0x1BC40C0,
                reinterpret_cast<void*>(&OnBasisWriter<Site::BasisZ>)});
        }
        if (executor) {
            sites.push_back({a_moduleBase + 0x682366, a_moduleBase + 0x1D27930,
                reinterpret_cast<void*>(&OnDynamicCopy)});
            sites.push_back({a_moduleBase + 0x68251E, a_moduleBase + 0x1BC3650,
                reinterpret_cast<void*>(&OnEvaluatorFeatureCommit)});
            sites.push_back({a_moduleBase + 0x682528, a_moduleBase + 0x1BC3540,
                reinterpret_cast<void*>(&OnEvaluatorNormalCommit)});
        }
        return sites;
    }
}
