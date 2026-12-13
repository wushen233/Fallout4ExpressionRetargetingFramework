#include "pch.h"

#include "retarget_executor.h"

#include "ferf/packed_basis.h"
#include "ferf/numeric_oracle.h"
#include <cfenv>
#include <chrono>
#include <charconv>
#include "ferf/packed_diff.h"
#include "ferf/retarget_state.h"
#include "ferf/tri_resource.h"
#include "ferf/topology.h"
#include "ferf/resource_binding.h"
#include "ferf/controlled_commit.h"

#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <mutex>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace ferf::retarget
{
    namespace
    {
        constexpr std::size_t kMaxTargetVertices = 8192;
        constexpr std::uint32_t kMaxTableRecords = 4096;
        constexpr std::uint32_t kPrimaryLimit = 176;
        constexpr std::uint32_t kSecondaryLimit = 255;
        constexpr std::size_t kPrimaryStride = 0x38;
        constexpr std::size_t kSecondaryStride = 0x30;

        using LockFn = void* (*)(void*);
        using UnlockFn = void (*)(void*);

        struct NativeRecord
        {
            std::uintptr_t address = 0;
            std::uint64_t nameHandle = 0;
            std::uint8_t type = 0;
            std::uintptr_t data = 0;
            std::uint32_t packedVertices = 0;
            std::uint32_t modelVertices = 0;
            std::uint32_t runs = 0;
            bool supported = false;
        };

        struct ResolvedInputs
        {
            std::array<unsigned, kNativeChannelCount> sources{};
            std::array<std::uintptr_t, kNativeChannelCount> records{};
            std::array<float, kNativeChannelCount> weights{};
            std::uint32_t count = 0;
            bool tableValid = false;
            bool recordsSupported = true;
            bool auxiliarySupported = true;
            bool secondarySeen = false;
        };

        struct DeclaredPart
        {
            std::uintptr_t npc = 0, part = 0;
            std::uint32_t npcId = 0, partId = 0, slotMask = 0, matches = 0;
            bool complete = false;
            bool operator==(const DeclaredPart&) const noexcept = default;
        };

        struct RecordAnchor
        {
            std::uintptr_t table = 0, primary = 0, payload = 0;
            std::uint32_t count = 0;
            bool valid = false;
            bool operator==(const RecordAnchor&) const noexcept = default;
        };

        struct RecordIdentity
        {
            std::uintptr_t record = 0;
            RecordAnchor anchor;
            bool operator==(const RecordIdentity&) const noexcept = default;
        };
        using RecordSet = std::array<RecordIdentity, kTargetLimit>;

        struct UpdateState
        {
            bool active = false;
            bool target = false;
            bool bindingObserved = false;
            bool controlledProcessed = false;
            std::uintptr_t actorIdentity = 0;
            std::uint64_t captureEpoch = 0;
            std::chrono::steady_clock::time_point updateStart{};
            std::uint64_t lifecycleEpoch = 0;
            DeclaredPart declared;
            ResourceChain resolverChain;
            void* node = nullptr;
            void* currentShape = nullptr;
            void* selectedShape = nullptr;
            void* basisShape = nullptr;
            void* decodeGeometry = nullptr;
            unsigned decodeEvaluatorEntries = 0;
            bool decodeBackendMatch = false;
            void* resolvedMorphData = nullptr;
            unsigned targetCandidates = 0;
            bool targetAmbiguous = false;
            bool resetEntered = false;
            std::uint32_t actor = 0;
            std::uint32_t race = 0;
            bool commitOpen = false;
            bool commitObserved = false;
            bool commitReturned = false;
            bool basisValid = false;
            bool basisMismatch = false;
            unsigned basisMask = 0;
            std::uintptr_t basisBase = 0;
            std::size_t basisStride = 0;
            std::array<std::uint16_t, kMaxTargetVertices * 3> basisExpected{};
        };

        struct TopologyEvidence
        {
            TopologyResult result;
            std::uintptr_t renderer = 0, indexBuffer = 0, data = 0;
            std::uint32_t vertices = 0, triangles = 0, dataSize = 0, maxDataSize = 0, offset = 0, width = 0;
            std::uint8_t cpuFlags = 0;
        };

        struct NumericState
        {
            std::uint8_t prepare = 0, floating = 0, packed = 0, proxyError = 0;
            ProxyShadowStatus proxyStatus = ProxyShadowStatus::NotAttempted;
            OwnedCommitComparison owned;
            std::uint32_t lockOwner = 0, lockDepthBefore = 0, lockDepthAfter = 0;
            std::uint64_t ownedFloatHash = 0, ownedPackedHash = 0;
            bool featureCommit = false;
            ControlledResult controlled = ControlledResult::None;
            ControlledGate controlledGate = ControlledGate::None;
            bool sessionSampled = false;
            unsigned sessionBudget = 0, sessionSelected = 0;
            ControlledState sessionState = ControlledState::Idle;
            std::uint64_t sessionPassed = 0, sessionSerial = 0;
            bool substituted = false;
            std::uint32_t appliedMismatch = 0;
            std::uint64_t appliedActualHash = 0;
            std::uintptr_t temporary = 0;
            std::uint32_t components = 0, commits = 0;
        };

        struct DispatchState
        {
            bool active = false;
            bool target = false;
            bool bindingStable = false;
            bool topologyMatch = false;
            bool planBuilt = false;
            NumericState numeric;
            TopologyEvidence topology;
            ResourceChain entryChain, lockedChain, exitChain;
            RecordAnchor entryAnchor, lockedAnchor, exitAnchor;
            bool lockedSample = false;
            bool evaluatorCalled = false;
            bool completeResolution = false;
            bool prefixMatch = false;
            bool actualAuxEligible = false;
            unsigned evaluatorEntries = 0;
            unsigned decodeBasis = 0;
            std::uint32_t actualCount = 0;
            bool injected = false;
            bool zeroFallback = false;
            void* morphData = nullptr;
            void* geometry = nullptr;
            std::uint32_t inputCount = 0;
            std::array<float, kNativeChannelCount> sourceWeights{};
            std::array<bool, kNativeChannelCount> sourcePresent{};
            std::uintptr_t indices{}, weights{}, evalRecords{}, evalWeights{}, evalAux{};
            Selection selection{};
            std::uint64_t filteredHash{}, candidatePacked{};
            diagnostics::BatchWitness evidence;
            bool lockChecked = false, recordsChecked = false;
            BatchPlan batch;
            bool matched = false;
            bool fallbackLock = false;
            ProxyEvalResult proxy;
            float rawProxyWeight = 0.0F;
            bool scaledExperiment = false;
            float gain = 1.0F;
            std::uintptr_t proxyRecord = 0;
            ResolvedInputs resolved;
        };

        using diagnostics::Stage;
        using Clock = std::chrono::steady_clock;
        using Counter = diagnostics::Counter;
        std::array<Counter, diagnostics::stageNames.size()> counters;
        struct Timer
        {
            Stage stage;
            Clock::time_point start = Clock::now();
            void Stop() noexcept
            {
                if (stage == Stage::Count) return;
                counters[static_cast<unsigned>(stage)].Add(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count());
                stage = Stage::Count;
            }
            ~Timer() { Stop(); }
        };

        struct Runtime
        {
            Config config;
            Status status;
            TriResource asset;
            std::optional<PackedDiff> packedProxy;
            const TriMorphRecord* assetRecord = nullptr;
            std::uint32_t sourceChannel = 0;
            std::size_t assetVertexCount = 0;
            std::uintptr_t moduleBase = 0;
            runtime::EvaluatorBackend backend = runtime::EvaluatorBackend::UnknownModified;
            Graph graph;
            class NameProbe : public RE::BSFixedString
            {
            public:
                NameProbe() = default;
                NameProbe(const char* a_name) :
                    RE::BSFixedString(a_name)
                {}

                [[nodiscard]] std::uintptr_t Handle() const noexcept
                {
                    return reinterpret_cast<std::uintptr_t>(hash_accessor());
                }
            };

            std::optional<DeltaCache> cache;
            std::vector<NameProbe> batchNames;
            RecordSet priorRecords{}, applicationRecords{};
            std::array<diagnostics::ReplacementEvent, 8> events{};
            diagnostics::ReplacementWitness replacement{};
            std::array<diagnostics::BatchWitness, 4> history{};
            std::uint64_t sequence = 0;
            std::array<std::atomic<std::uint64_t>, diagnostics::reasons.size()> rejects{};
            std::atomic<std::uint64_t> batchExact{}, batchFallback{}, batchRejected{};
            NameProbe proxyName;
            LockFn acquireGeometry = nullptr;
            UnlockFn releaseGeometry = nullptr;
            BindingObservation binding;
            ControlledCommitSession controlled;
            ObservedBinding priorReadyToken{}, applicationToken{};
            std::uint64_t priorReadyEpoch = 0, applicationEpoch = 0;
            std::uint64_t priorReadyCapture = 0, applicationCapture = 0;
            std::atomic<std::uintptr_t> pendingNode{0};
            std::atomic<std::uint64_t> outsideCaptureApplied{0}, targetTimedUpdates{0}, targetUpdateTotalNs{0}, targetUpdateMaxNs{0};
            std::uint32_t priorReadyThread = 0, applicationThread = 0;
            std::atomic<std::uint64_t> controlledPassed{0}, controlledFailed{0}, recoveryPassed{0}, recoveryFailed{0};
            std::mutex bindingMutex;
            std::atomic<std::uint64_t> lifecycleEpoch{1};
            std::atomic_bool loadBlocked{false};
            bool resourceLayoutVerified = false;
            std::atomic<std::uint32_t> ownerThread{ 0 };
            std::atomic_bool stickyWriteDisabled{ false };
            std::atomic<std::uint64_t> numericAttempts{ 0 }, numericPassed{ 0 }, proxyShadowPrepared{ 0 }, proxyShadowFailed{ 0 };
            std::atomic<std::uint64_t> ownedCommitAttempts{ 0 }, ownedCommitReady{ 0 };
            std::atomic<std::uint64_t> builtShadowPlans{ 0 };
            std::atomic<std::uint64_t> candidateShadowPlans{ 0 };
            std::atomic<std::uint64_t> mergedExecutions{ 0 };
            std::atomic<std::uint64_t> zeroNativeExecutions{ 0 };
            std::atomic<std::uint64_t> rejectedPlans{ 0 };
            std::atomic<std::uint64_t> lastRecordCount{ 0 };
            std::atomic<std::uint64_t> lastProxyWeightBits{ 0 };

            void Reset() noexcept
            {
                config = {};
                status = {};
                asset = {};
                packedProxy.reset();
                assetRecord = nullptr;
                sourceChannel = 0;
                assetVertexCount = 0;
                moduleBase = 0;
                backend = runtime::EvaluatorBackend::UnknownModified;
                graph.Clear();
                cache.reset();
                batchNames.clear();
                priorRecords = {};
                applicationRecords = {};
                events = {};
                history = {};
                sequence = 0;
                for (auto& count : rejects) count.store(0);
                batchExact = batchFallback = batchRejected = 0;
                for (auto& c : counters) {
                    c.count = c.total = c.maximum = 0;
                    for (auto& b : c.buckets) b = 0;
                }
                proxyName = NameProbe{};
                acquireGeometry = nullptr;
                releaseGeometry = nullptr;
                binding = {};
                controlled = ControlledCommitSession{};
                priorReadyToken = {}; applicationToken = {};
                priorReadyEpoch = applicationEpoch = 0;
                priorReadyCapture = applicationCapture = 0;
                pendingNode.store(0);
                outsideCaptureApplied.store(0); targetTimedUpdates.store(0);
                targetUpdateTotalNs.store(0); targetUpdateMaxNs.store(0);
                priorReadyThread = applicationThread = 0;
                controlledPassed.store(0); controlledFailed.store(0);
                recoveryPassed.store(0); recoveryFailed.store(0);
                lifecycleEpoch.store(1);
                loadBlocked.store(false);
                resourceLayoutVerified = false;
                ownerThread.store(0);
                stickyWriteDisabled.store(false);
                numericAttempts.store(0);
                numericPassed.store(0);
                proxyShadowPrepared.store(0);
                proxyShadowFailed.store(0);
                ownedCommitAttempts.store(0);
                ownedCommitReady.store(0);
                builtShadowPlans.store(0);
                candidateShadowPlans.store(0);
                mergedExecutions.store(0);
                zeroNativeExecutions.store(0);
                rejectedPlans.store(0);
                lastRecordCount.store(0);
                lastProxyWeightBits.store(0);
            }
        };

        Runtime g_runtime;
        inline thread_local unsigned t_updateDepth = 0;
        inline thread_local UpdateState t_update;
        inline thread_local diagnostics::ReplacementEvent proof;
        inline thread_local std::array<std::uint8_t, kMaxTargetVertices * 7> t_packedScratch;
        inline thread_local std::array<std::uint8_t, 256 * 1024> t_topologyScratch;
        constexpr std::size_t kMaxTopologyTriangles = 16384;
        inline thread_local std::array<std::uint64_t, kMaxTopologyTriangles> t_expectedTriangles, t_actualTriangles;
        inline thread_local DispatchState t_dispatch;
        inline thread_local RecordSet t_records;
        inline thread_local std::array<float, kMaxTargetVertices * 3> t_nativeXYZ, t_mergedXYZ, t_actualXYZ, t_ownedXYZ, t_filtered, t_scalar;
        inline thread_local std::array<std::uint8_t, kMaxTargetVertices * 60> t_numericPacked;

        template<class T>
        std::uint64_t NumericHash(std::span<T> values) noexcept
        {
            std::uint64_t hash = 0xCBF29CE484222325ull;
            for (const auto b : std::as_bytes(values)) {
                hash = (hash ^ std::to_integer<std::uint8_t>(b)) * 0x100000001B3ull;
            }
            return hash;
        }

        template<class T>
        bool ReadRaw(std::uintptr_t a_address, T& a_value) noexcept
        {
            SIZE_T read = 0;
            return a_address &&
                ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a_address),
                    &a_value, sizeof(a_value), &read) &&
                read == sizeof(a_value);
        }

        bool ReadBytes(std::uintptr_t a_address, void* a_output, std::size_t a_size) noexcept
        {
            SIZE_T read = 0;
            return a_address && a_output && a_size &&
                ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a_address),
                    a_output, a_size, &read) &&
                read == a_size;
        }

        bool RangeReadable(std::uintptr_t a_address, std::size_t a_size) noexcept
        {
            if (!a_address || a_size == 0) {
                return false;
            }
            MEMORY_BASIC_INFORMATION memory{};
            if (!VirtualQuery(reinterpret_cast<const void*>(a_address), &memory, sizeof(memory)) ||
                memory.State != MEM_COMMIT || (memory.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
                return false;
            }
            const auto start = reinterpret_cast<std::uintptr_t>(memory.BaseAddress);
            return a_address >= start && a_size <= start + memory.RegionSize - a_address;
        }

        bool ReadNativeRecord(std::uintptr_t a_address, NativeRecord& a_record) noexcept
        {
            a_record = {};
            std::array<std::uint8_t, kPrimaryStride> bytes{};
            if (!RangeReadable(a_address, bytes.size()) || !ReadBytes(a_address, bytes.data(), bytes.size())) {
                return false;
            }
            std::memcpy(&a_record.nameHandle, bytes.data(), sizeof(a_record.nameHandle));
            a_record.type = bytes[0x08];
            std::memcpy(&a_record.data, bytes.data() + 0x10, sizeof(a_record.data));
            std::memcpy(&a_record.packedVertices, bytes.data() + 0x2C, sizeof(a_record.packedVertices));
            std::memcpy(&a_record.modelVertices, bytes.data() + 0x30, sizeof(a_record.modelVertices));
            std::memcpy(&a_record.runs, bytes.data() + 0x34, sizeof(a_record.runs));
            a_record.address = a_address;
            a_record.supported =
                a_record.nameHandle != 0 && a_record.type == 0 && a_record.data != 0 &&
                a_record.packedVertices != 0 && a_record.packedVertices <= a_record.modelVertices &&
                a_record.modelVertices <= kMaxTargetVertices && a_record.runs != 0;
            return true;
        }

        TopologyEvidence ComputeTopology(void* geometry, const TriResource& asset) noexcept
        {
            Timer sampleTopology{Stage::Topology};
            TopologyEvidence e;
            const auto fail = [&](TopologyStatus status) { e.result.status = status; return e; };
            if (!geometry) { return fail(TopologyStatus::DomainMismatch); }
            const auto* shape = static_cast<const RE::BSTriShape*>(geometry);
            e.vertices = shape->numVertices;
            e.triangles = shape->numTriangles;
            e.renderer = reinterpret_cast<std::uintptr_t>(shape->rendererData);
            if (!e.renderer) { return fail(TopologyStatus::NoRenderer); }
            // Pinned CommonLibF4 TriShape::indexBuffer +0x10, Buffer layout 0x50.
            static_assert(sizeof(RE::BSGraphics::TriShape) == 0x20);
            static_assert(sizeof(RE::BSGraphics::IndexBuffer) == 0x50);
            if (!ReadRaw(e.renderer + 0x10, e.indexBuffer)) { return fail(TopologyStatus::Unreadable); }
            if (!e.indexBuffer) { return fail(TopologyStatus::NoIndexBuffer); }
            std::array<std::uint8_t, 0x50> header{}, after{};
            if (!ReadBytes(e.indexBuffer, header.data(), header.size())) { return fail(TopologyStatus::Unreadable); }
            std::memcpy(&e.data, header.data() + 0x08, sizeof(e.data));
            std::memcpy(&e.maxDataSize, header.data() + 0x30, 4);
            std::memcpy(&e.dataSize, header.data() + 0x34, 4);
            std::memcpy(&e.offset, header.data() + 0x48, 4);
            std::uint32_t pendingRequests = 0;
            std::uintptr_t gpuBuffer = 0;
            std::memcpy(&pendingRequests, header.data() + 0x44, 4);
            std::memcpy(&gpuBuffer, header.data(), sizeof(gpuBuffer));
            const bool audited = runtime::VerifyOgCpuIndexLayout(g_runtime.moduleBase);
            e.cpuFlags = (header[0x4C] ? 1 : 0) | (header[0x4D] ? 2 : 0) | (header[0x4E] ? 4 : 0) |
                (pendingRequests ? 8 : 0) | (audited ? 16 : 0) | (gpuBuffer ? 32 : 0);
            if (e.vertices != asset.vertexCount || e.triangles != asset.triangleCount ||
                !e.triangles || asset.triangleIndices.size() != static_cast<std::size_t>(e.triangles) * 3) {
                return fail(TopologyStatus::DomainMismatch);
            }
            if (e.triangles > kMaxTopologyTriangles) { return fail(TopologyStatus::Limit); }
            const auto window = SelectCpuIndexWindow(e.data, e.dataSize, e.maxDataSize,
                e.offset, e.triangles, e.cpuFlags, t_topologyScratch.size());
            if (window.status != TopologyStatus::Exact) { return fail(window.status); }
            e.width = window.width;
            if (!ReadBytes(window.source, t_topologyScratch.data(), window.bytes) ||
                !ReadBytes(e.indexBuffer, after.data(), after.size())) {
                return fail(TopologyStatus::Unreadable);
            }
            std::uintptr_t currentIndex = 0;
            if (!ReadRaw(e.renderer + 0x10, currentIndex) || currentIndex != e.indexBuffer ||
                reinterpret_cast<std::uintptr_t>(shape->rendererData) != e.renderer ||
                shape->numVertices != e.vertices || shape->numTriangles != e.triangles ||
                std::memcmp(header.data(), after.data(), 16) ||
                std::memcmp(header.data() + 0x30, after.data() + 0x30, 8) ||
                std::memcmp(header.data() + 0x44, after.data() + 0x44, 11)) {
                return fail(TopologyStatus::MetadataChanged);
            }
            e.result = CompareTopology(asset.triangleIndices,
                std::span(t_topologyScratch).first(e.dataSize), e.width, e.vertices,
                t_expectedTriangles, t_actualTriangles);
            return e;
        }

        // Bounded leaf traversal mirrors the fixed-string pool indirection;
        // no string interning, refcount changes or additional engine locks.
        std::uintptr_t LeafHandle(std::uintptr_t handle) noexcept
        {
            for (unsigned depth = 0; handle && depth < 8; ++depth) {
                std::uint16_t flags = 0;
                if (!ReadRaw(handle + 8, flags)) { return 0; }
                if (!(flags & 0x4000)) { return handle; }
                if (!ReadRaw(handle + 0x10, handle)) { return 0; }
            }
            return 0;
        }

        bool DeclaredPathMatches(std::uintptr_t handle) noexcept
        {
            const auto leaf = LeafHandle(handle);
            std::uint16_t flags = 0;
            std::uint32_t length = 0;
            std::array<char, 512> path{};
            if (!leaf || !ReadRaw(leaf + 8, flags) || (flags & 0x8000) ||
                !ReadRaw(leaf + 0x10, length) || !length || length >= path.size() ||
                !ReadBytes(leaf + 0x18, path.data(), length)) { return false; }
            auto a = std::string_view(path.data(), length);
            auto b = std::string_view(g_runtime.config.proxyTriPath);
            const auto norm = [](char c) {
                if (c == '\\') { return '/'; }
                return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
            };
            const auto strip = [&](std::string_view v) {
                constexpr std::string_view prefix = "meshes/";
                if (v.size() >= prefix.size()) {
                    bool equal = true;
                    for (std::size_t i = 0; i < prefix.size(); ++i) { equal &= norm(v[i]) == prefix[i]; }
                    if (equal) { v.remove_prefix(prefix.size()); }
                }
                return v;
            };
            a = strip(a); b = strip(b);
            if (a.size() != b.size()) { return false; }
            for (std::size_t i = 0; i < a.size(); ++i) { if (norm(a[i]) != norm(b[i])) { return false; } }
            return true;
        }

        DeclaredPart FindDeclaredPart(std::uintptr_t npc) noexcept
        {
            DeclaredPart out;
            out.npc = npc;
            if (!npc || !ReadRaw(npc + 0x14, out.npcId)) { return out; }
            // Only the actor's stored base/template lists and extra parts;
            // deliberately do not traverse the mutable alternate-list map.
            std::array<std::uintptr_t, 64> parts{};
            std::size_t count = 0;
            const auto append = [&](std::uintptr_t part) {
                if (!part) { return false; }
                if (std::find(parts.begin(), parts.begin() + count, part) != parts.begin() + count) { return true; }
                if (count == parts.size()) { return false; }
                parts[count++] = part;
                return true;
            };
            std::array<std::uintptr_t, 8> visited{};
            for (unsigned depth = 0; npc; ++depth) {
                if (depth == visited.size() || std::find(visited.begin(), visited.begin() + depth, npc) != visited.begin() + depth) { return out; }
                visited[depth] = npc;
                std::uintptr_t list = 0, next = 0;
                std::uint8_t size = 0, type = 0;
                if (!ReadRaw(npc + 0x1A, type) || type != static_cast<std::uint8_t>(RE::TESNPC::FORM_ID) ||
                    !ReadRaw(npc + 0x2D0, list) || !ReadRaw(npc + 0x2E8, size) || size > parts.size() ||
                    !ReadRaw(npc + 0x270, next)) { return out; }
                for (unsigned i = 0; i < size; ++i) {
                    std::uintptr_t p = 0;
                    if (!list || !ReadRaw(list + i * 8, p) || !append(p)) { return out; }
                }
                npc = next;
            }
            for (std::size_t i = 0; i < count; ++i) {
                const auto p = parts[i];
                std::uint8_t type = 0;
                std::uint32_t id = 0, size = 0, capacity = 0;
                std::uintptr_t extras = 0;
                if (!ReadRaw(p + 0x1A, type) || type != static_cast<std::uint8_t>(RE::BGSHeadPart::FORM_ID) ||
                    !ReadRaw(p + 0x14, id) || !ReadRaw(p + 0x78, extras) ||
                    !ReadRaw(p + 0x80, capacity) || !ReadRaw(p + 0x88, size) ||
                    size > capacity || size > parts.size()) { return out; }
                for (unsigned j = 0; j < size; ++j) {
                    std::uintptr_t e = 0;
                    if (!extras || !ReadRaw(extras + j * 8, e) || !append(e)) { return out; }
                }
                std::uint32_t slots = 0;
                for (unsigned slot = 0; slot < 3; ++slot) {
                    std::uintptr_t handle = 0;
                    if (!ReadRaw(p + 0xD0 + slot * 0x30, handle)) { return out; }
                    if (DeclaredPathMatches(handle)) { slots |= 1u << slot; }
                }
                if (slots) {
                    ++out.matches;
                    if (out.matches == 1) { out.part = p; out.partId = id; out.slotMask = slots; }
                }
            }
            out.complete = true;
            if (out.matches != 1) { out.part = 0; out.partId = 0; out.slotMask = 0; }
            return out;
        }

        ResourceChain ReadResourceChain(void* node, void* geometry, void* expected) noexcept
        {
            Timer sampleResource{Stage::Resource};
            ResourceChain r;
            const auto fail = [&](std::uint8_t status) { r.status = status; return r; };
            if (!g_runtime.resourceLayoutVerified) { return fail(2); }
            const auto shape = reinterpret_cast<std::uintptr_t>(geometry);
            const auto n = reinterpret_cast<std::uintptr_t>(node);
            if (!shape || !n || !expected) { return fail(3); }
            std::uintptr_t key = 0, array = 0;
            std::uint32_t size = 0, capacity = 0;
            if (!ReadRaw(g_runtime.moduleBase + 0x5A00EA0, key) || !(key = LeafHandle(key)) ||
                !ReadRaw(shape + 0x20, r.container) || !r.container ||
                !ReadRaw(r.container, array) || !ReadRaw(r.container + 8, capacity) ||
                !ReadRaw(r.container + 0x10, size) || !array || !size || size > capacity || size > 64) { return fail(4); }
            unsigned matches = 0, matchedIndex = 0;
            for (unsigned i = 0; i < size; ++i) {
                std::uintptr_t extra = 0, name = 0;
                if (!ReadRaw(array + i * 8, extra) || !extra || !ReadRaw(extra + 0x10, name)) { return fail(4); }
                if (LeafHandle(name) == key) { r.extra = extra; matchedIndex = i; ++matches; }
            }
            if (matches != 1) { return fail(5); }
            if (!ReadRaw(r.extra + 0x18, r.holder) || !r.holder ||
                !ReadRaw(r.holder + 0x18, r.holderLock)) { return fail(6); }
            if (r.holderLock) { return fail(7); }
            std::uintptr_t intermediate = 0;
            if (!ReadRaw(r.holder + 0x10, r.link) || !r.link ||
                !ReadRaw(r.link + 0x18, r.middle) || !r.middle ||
                !ReadRaw(r.middle + 0x20, r.owner) || !r.owner ||
                !ReadRaw(r.owner + 0x58, r.morphData) || !r.morphData ||
                !ReadRaw(r.morphData + 8, r.refs) ||
                !ReadRaw(n + 0x180, r.nodeResource) || !ReadRaw(n + 0x170, r.animation)) { return fail(6); }
            if (r.morphData != reinterpret_cast<std::uintptr_t>(expected) || !r.refs) { return fail(8); }
            std::uint32_t afterSize = 0, lock = 0;
            std::uintptr_t afterArray = 0;
            if (!ReadRaw(shape + 0x20, intermediate) || intermediate != r.container ||
                !ReadRaw(r.container, afterArray) || afterArray != array ||
                !ReadRaw(r.container + 0x10, afterSize) || afterSize != size ||
                !ReadRaw(array + matchedIndex * 8, intermediate) || intermediate != r.extra ||
                !ReadRaw(r.extra + 0x18, intermediate) || intermediate != r.holder ||
                !ReadRaw(r.holder + 0x10, intermediate) || intermediate != r.link ||
                !ReadRaw(r.link + 0x18, intermediate) || intermediate != r.middle ||
                !ReadRaw(r.middle + 0x20, intermediate) || intermediate != r.owner ||
                !ReadRaw(r.owner + 0x58, intermediate) || intermediate != r.morphData ||
                !ReadRaw(r.holder + 0x18, lock) || lock ||
                !ReadRaw(n + 0x180, intermediate) || intermediate != r.nodeResource ||
                !ReadRaw(n + 0x170, intermediate) || intermediate != r.animation) { return fail(9); }
            r.status = 1;
            return r;
        }

        RecordAnchor ReadRecordAnchor(void* fmd, std::uintptr_t record) noexcept
        {
            RecordAnchor a;
            if (!fmd || !record || !ReadRaw(reinterpret_cast<std::uintptr_t>(fmd) + 0x10, a.table) || !a.table ||
                !ReadRaw(a.table, a.primary) || !a.primary ||
                !ReadRaw(a.table + 0x10, a.count) || !a.count || a.count > kMaxTableRecords ||
                record < a.primary || (record - a.primary) % kPrimaryStride ||
                (record - a.primary) / kPrimaryStride >= a.count ||
                !ReadRaw(record + 0x10, a.payload) || !a.payload) { return a; }
            a.valid = true;
            return a;
        }

        bool ReadTable(void* a_morphData, std::uintptr_t& a_table, std::uint32_t& a_primaryCount,
                       std::uintptr_t& a_primaryBase, std::uint32_t& a_secondaryCount) noexcept
        {
            a_table = 0;
            a_primaryCount = 0;
            a_primaryBase = 0;
            a_secondaryCount = 0;
            const auto morphData = reinterpret_cast<std::uintptr_t>(a_morphData);
            if (!morphData || !ReadRaw(morphData + 0x10, a_table) || !a_table ||
                !ReadRaw(a_table, a_primaryBase) || !ReadRaw(a_table + 0x10, a_primaryCount) ||
                !ReadRaw(a_table + 0x28, a_secondaryCount) ||
                a_primaryCount > kMaxTableRecords || a_secondaryCount > kMaxTableRecords) {
                return false;
            }
            return a_primaryBase == 0 || RangeReadable(a_primaryBase, a_primaryCount * kPrimaryStride);
        }

        bool ResolveInputs(void* a_morphData, std::uint32_t a_count,
                           const std::uint32_t* a_indices, const float* a_weights,
                           ResolvedInputs& a_resolved) noexcept
        {
            a_resolved = {};
            if (!a_morphData || a_count > kNativeChannelCount || a_indices == nullptr || a_weights == nullptr ||
                !RangeReadable(reinterpret_cast<std::uintptr_t>(a_indices), a_count * sizeof(std::uint32_t)) ||
                !RangeReadable(reinterpret_cast<std::uintptr_t>(a_weights), a_count * sizeof(float))) {
                return false;
            }
            std::uintptr_t table = 0;
            std::uintptr_t primary = 0;
            std::uint32_t primaryCount = 0;
            std::uint32_t secondaryCount = 0;
            if (!ReadTable(a_morphData, table, primaryCount, primary, secondaryCount)) {
                return false;
            }
            a_resolved.tableValid = true;

            const auto morphData = reinterpret_cast<std::uintptr_t>(a_morphData);
            std::array<std::uint8_t, 108> channelMap{};
            if (!ReadBytes(morphData + 0x18, channelMap.data(), channelMap.size())) {
                return false;
            }
            std::uintptr_t auxiliary = 0;
            if (!ReadRaw(morphData + 0x88, auxiliary)) {
                return false;
            }
            for (std::uint32_t input = 0; input < a_count; ++input) {
                const auto channel = a_indices[input];
                if (channel >= kNativeChannelCount || !std::isfinite(a_weights[input]) ||
                    a_weights[input] < 0.0F || a_weights[input] > 1.0F) {
                    return false;
                }
                if (auxiliary) {
                    std::uintptr_t entry = 0;
                    if (!ReadRaw(auxiliary + channel * sizeof(std::uintptr_t), entry)) {
                        return false;
                    }
                    if (entry != 0) {
                        a_resolved.auxiliarySupported = false;
                    }
                }
                bool mapped = false;
                std::uint32_t index = kSecondaryLimit;
                for (std::size_t mapOffset = 0; mapOffset + 1 < channelMap.size(); mapOffset += 2) {
                    if (channelMap[mapOffset] == channel) {
                        if (mapped) return false;
                        mapped = true;
                        index = channelMap[mapOffset + 1];
                        if (!g_runtime.config.selective) break;
                    }
                }
                if (index == kSecondaryLimit) {
                    continue;
                }
                if (index >= kSecondaryLimit) {
                    continue;
                }
                std::uintptr_t record = 0;
                if (index < kPrimaryLimit) {
                    if (index >= primaryCount) {
                        return false;
                    }
                    record = primary + index * kPrimaryStride;
                } else {
                    a_resolved.secondarySeen = true;
                    a_resolved.recordsSupported = false;
                    continue;
                }
                NativeRecord view{};
                if (!ReadNativeRecord(record, view) || !view.supported) {
                    a_resolved.recordsSupported = false;
                    continue;
                }
                if (a_resolved.count == a_resolved.records.size()) {
                    return false;
                }
                if (g_runtime.config.selective) {
                    for (unsigned j=0; j<a_resolved.count; ++j)
                        if (a_resolved.records[j] == record) return false;
                }
                a_resolved.sources[a_resolved.count] = channel;
                a_resolved.records[a_resolved.count] = record;
                a_resolved.weights[a_resolved.count] = a_weights[input];
                ++a_resolved.count;
            }
            return true;
        }

        bool ValidateProxyBinding(
            void* a_geometry, void* a_morphData, std::uintptr_t& a_table,
            std::uint32_t& a_primaryCount, std::uintptr_t& a_record) noexcept
        {
            std::uintptr_t primary = 0;
            std::uint32_t secondary = 0;
            a_record = 0;
            if (!g_runtime.assetRecord || !ReadTable(
                    a_morphData, a_table, a_primaryCount, primary, secondary) ||
                primary == 0 || a_primaryCount == 0) {
                return false;
            }
            const auto wanted = g_runtime.proxyName.Handle();
            unsigned matches = 0;
            for (std::uint32_t index = 0; index < a_primaryCount; ++index) {
                std::uint64_t handle = 0;
                const auto candidate = primary + index * kPrimaryStride;
                if (!ReadRaw(candidate, handle)) {
                    return false;
                }
                if (handle == wanted) {
                    a_record = candidate;
                    ++matches;
                }
            }
            if (matches != 1) {
                return false;
            }
            NativeRecord view{};
            if (!ReadNativeRecord(a_record, view) || !view.supported ||
                view.nameHandle != g_runtime.proxyName.Handle() ||
                view.modelVertices != g_runtime.asset.vertexCount) {
                return false;
            }
            float scale = 0.0F;
            if (!ReadRaw(a_record + 0x28, scale) ||
                !std::isfinite(scale) || scale != g_runtime.assetRecord->scale) {
                return false;
            }
            std::uint32_t dataPresent = 0;
            if (!g_runtime.packedProxy || !ReadRaw(a_record + 0x20, dataPresent) || dataPresent == 0 ||
                g_runtime.packedProxy->bytes.size() > t_packedScratch.size() ||
                view.packedVertices != g_runtime.packedProxy->packedVertices ||
                view.runs != g_runtime.packedProxy->runCount) {
                return false;
            }
            const auto observed = std::span(t_packedScratch).first(g_runtime.packedProxy->bytes.size());
            if (!ReadBytes(view.data, observed.data(), observed.size()) ||
                !g_runtime.packedProxy->Matches(view.modelVertices, view.packedVertices, view.runs, scale, observed)) {
                return false;
            }
            const auto geometry = static_cast<RE::BSTriShape*>(a_geometry);
            return geometry && geometry->numVertices == g_runtime.asset.vertexCount;
        }

        bool VerifyFingerprint() noexcept
        {
            Timer timer{Stage::Fingerprint};
            return runtime::VerifyOgResourceChain(g_runtime.moduleBase);
        }

        bool CheckBatchRecords(bool bind) noexcept
        {
            if (!g_runtime.cache) return true;
            const auto& names = g_runtime.batchNames;
            const auto& anchor = t_dispatch.entryAnchor;
            if (!anchor.valid || names.size() != g_runtime.cache->Size()) return false;
            if (bind) {
                t_records = {};
                if (anchor.count > kMaxTableRecords || anchor.count > (UINTPTR_MAX - anchor.primary) / kPrimaryStride) return false;
                static thread_local std::array<std::uint8_t, kMaxTableRecords * kPrimaryStride> table;
                if (!ReadBytes(anchor.primary, table.data(), anchor.count * kPrimaryStride)) return false;
                for (std::uint32_t j = 0; j < anchor.count; ++j) {
                    const auto address = anchor.primary + j * kPrimaryStride;
                    std::uintptr_t handle = 0;
                    std::memcpy(&handle, table.data() + j * kPrimaryStride, sizeof(handle));
                    for (std::size_t i = 0; i < names.size(); ++i) {
                        if (handle != names[i].Handle()) continue;
                        if (!handle || t_records[i].record) return false;
                        t_records[i] = {address, ReadRecordAnchor(t_dispatch.morphData, address)};
                    }
                }
            }
            for (std::size_t i = 0; i < names.size(); ++i) {
                const auto& [address, entry] = t_records[i];
                if (!entry.valid || entry.table != anchor.table || entry.primary != anchor.primary ||
                    entry.count != anchor.count || entry != ReadRecordAnchor(t_dispatch.morphData, address)) return false;
                for (std::size_t j = 0; j < t_dispatch.resolved.count; ++j) {
                    if (address == t_dispatch.resolved.records[j]) return false;
                }
                NativeRecord view{};
                float scale = 0;
                std::uint32_t present = 0;
                Timer payloadTimer{Stage::Payload};
                const auto& diff = g_runtime.cache->Payload(i);
                if (!ReadNativeRecord(address, view) || !view.supported || view.data != entry.payload ||
                    view.nameHandle != names[i].Handle() || !ReadRaw(address + 0x28, scale) ||
                    !ReadRaw(address + 0x20, present) || !present || diff.bytes.size() > t_packedScratch.size()) return false;
                const auto bytes = std::span(t_packedScratch).first(diff.bytes.size());
                if (view.modelVertices != diff.modelVertices || view.packedVertices != diff.packedVertices ||
                    view.runs != diff.runCount || !ReadBytes(view.data, bytes.data(), bytes.size()) ||
                    !diff.Matches(view.modelVertices, view.packedVertices, view.runs, scale, bytes) ||
                    entry != ReadRecordAnchor(t_dispatch.morphData, address)) return false;
            }
            return true;
        }

        bool ReadBaseDirectoryFile(const std::string& a_relative, std::vector<std::uint8_t>& a_bytes) noexcept
        {
            a_bytes.clear();
            std::filesystem::path path(a_relative);
            if (path.is_absolute()) {
                return false;
            }
            for (const auto& component : path) {
                if (component == L"..") {
                    return false;
                }
            }
            std::ifstream stream(std::filesystem::path(L"Data") / path, std::ios::binary);
            if (!stream) {
                return false;
            }
            stream.seekg(0, std::ios::end);
            const auto size = stream.tellg();
            if (size <= 0 || size > 64 * 1024 * 1024) {
                return false;
            }
            stream.seekg(0, std::ios::beg);
            a_bytes.resize(static_cast<std::size_t>(size));
            stream.read(reinterpret_cast<char*>(a_bytes.data()), static_cast<std::streamsize>(a_bytes.size()));
            return static_cast<bool>(stream);
        }

        bool Sha256Hex(const std::vector<std::uint8_t>& a_bytes, std::string& a_hex) noexcept
        {
            BCRYPT_ALG_HANDLE algorithm = nullptr;
            BCRYPT_HASH_HANDLE hash = nullptr;
            DWORD objectSize = 0;
            DWORD result = 0;
            std::vector<std::uint8_t> object;
            std::array<std::uint8_t, 32> digest{};
            if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
                BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
                    reinterpret_cast<PUCHAR>(&objectSize), sizeof(objectSize), &result, 0) < 0) {
                if (algorithm) {
                    BCryptCloseAlgorithmProvider(algorithm, 0);
                }
                return false;
            }
            object.resize(objectSize);
            if (BCryptCreateHash(algorithm, &hash, object.data(), objectSize, nullptr, 0, 0) < 0 ||
                BCryptHashData(hash, const_cast<PUCHAR>(a_bytes.data()),
                    static_cast<ULONG>(a_bytes.size()), 0) < 0 ||
                BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) < 0) {
                if (hash) {
                    BCryptDestroyHash(hash);
                }
                BCryptCloseAlgorithmProvider(algorithm, 0);
                return false;
            }
            BCryptDestroyHash(hash);
            BCryptCloseAlgorithmProvider(algorithm, 0);
            static constexpr char digits[] = "0123456789abcdef";
            a_hex.resize(digest.size() * 2);
            for (std::size_t index = 0; index < digest.size(); ++index) {
                a_hex[index * 2] = digits[digest[index] >> 4];
                a_hex[index * 2 + 1] = digits[digest[index] & 0x0F];
            }
            return true;
        }

        bool IsUppercaseHex64(std::string_view a_value) noexcept
        {
            return a_value.size() == 64 && std::ranges::all_of(a_value, [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
        }

        std::string ReadProfileString(
            const wchar_t* a_key, const wchar_t* a_default, const std::filesystem::path& a_path) noexcept
        {
            std::array<wchar_t, 1024> value{};
            const auto length = GetPrivateProfileStringW(
                L"Retarget", a_key, a_default, value.data(),
                static_cast<DWORD>(value.size()), a_path.c_str());
            if (length == 0 || length >= value.size() - 1) {
                return {};
            }
            const auto bytes = WideCharToMultiByte(CP_UTF8, 0, value.data(),
                static_cast<int>(length), nullptr, 0, nullptr, nullptr);
            if (bytes <= 0) {
                return {};
            }
            std::string result(static_cast<std::size_t>(bytes), '\0');
            WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(length),
                result.data(), bytes, nullptr, nullptr);
            return result;
        }
    }

    Config LoadConfig() noexcept
    {
        Config config;
        std::error_code error;
        const auto path = std::filesystem::absolute(L"Data/F4SE/Plugins/FERF/FERF.ini", error);
        if (error) {
            config.valid = false;
            config.reason = "cannot resolve FERF.ini";
            return config;
        }
        config.enabled = GetPrivateProfileIntW(L"Retarget", L"EnableRetargetExecutor", 0, path.c_str()) == 1;
        config.write = GetPrivateProfileIntW(L"Retarget", L"EnableRetargetWrite", 0, path.c_str()) == 1;
        config.controlledCommit = GetPrivateProfileIntW(L"Retarget", L"EnableControlledCommitExperiment", 0, path.c_str()) == 1;
        config.continuousCommit = GetPrivateProfileIntW(L"Retarget", L"EnableContinuousCommitExperiment", 0, path.c_str()) == 1;
        config.persistentCommit = GetPrivateProfileIntW(L"Retarget", L"EnablePersistentCommitExperiment", 0, path.c_str()) == 1;
        config.persistentGainPercent = GetPrivateProfileIntW(L"Retarget", L"PersistentProxyGainPercent", 5, path.c_str());
        config.discovery = GetPrivateProfileIntW(L"Retarget", L"RetargetDiscovery", 0, path.c_str()) == 1;
        config.requireReset = GetPrivateProfileIntW(L"Retarget", L"RequireResetEachUpdate", 1, path.c_str()) == 1;
        config.targetShapeName = ReadProfileString(L"TargetShapeName", L"", path);
        config.proxyTriPath = ReadProfileString(L"ProxyTriPath", L"", path);
        config.proxyTriSha256 = ReadProfileString(L"ProxyTriSha256", L"", path);
        config.proxyRecordName = ReadProfileString(L"ProxyRecordName", L"FERF_Test_Mouth_Open", path);
        config.sourceChannelName = ReadProfileString(L"ProxySourceChannel", L"JawOpen", path);
        config.measurement = ReadProfileString(L"MeasurementMode", L"Legacy", path);
        const auto& mode = config.measurement;
        const auto schema = ReadProfileString(L"ExpressionSchema", L"", path);
        const bool replacement = mode == "ReplacementCommit";
        if (ReadProfileString(L"EnableReplacementCommitExperiment", L"0", path) != (replacement ? "1" : "0") ||
            (replacement && schema != "1")) {
            config.valid = false;
            config.reason = "replacement requires independent opt-in and schema 1";
            return config;
        }
        config.selective = !schema.empty();
        if (config.selective && !replacement && (schema != "1" || mode != "MultiProxy" || config.write ||
            config.controlledCommit || config.continuousCommit || config.persistentCommit)) {
            config.valid = false;
            config.reason = "expression profile requires read-only MultiProxy";
            return config;
        }
        config.strict = replacement || mode == "StrictCommit";
        const bool known = config.strict || mode == "Legacy" || mode == "NativeBaseline" || mode == "Shadow" ||
            mode == "SingleProxy" || mode == "MultiProxy";
        if (!known || ReadProfileString(L"EnableBatchCommitExperiment", L"0", path) != (config.strict ? "1" : "0") ||
            (!config.strict && mode != "Legacy" && mode != "SingleProxy" && config.write) ||
            (config.strict && (!config.write || !config.controlledCommit)) ||
            (mode == "SingleProxy" && !config.persistentCommit)) {
            config.valid = false;
            config.reason = "invalid measurement mode or unsupported batch write";
            return config;
        }
        if (config.strict || mode == "MultiProxy") {
            const auto parse = [](std::string_view text, auto& value) {
                const auto end = text.data() + text.size();
                const auto result = std::from_chars(text.data(), end, value);
                return result.ec == std::errc{} && result.ptr == end;
            };
            unsigned count = 0;
            config.valid = parse(ReadProfileString(L"BatchEdgeCount", L"", path), count) &&
                count && count <= kNativeChannelCount * kTargetLimit &&
                parse(ReadProfileString(L"BatchGain", L"1", path), config.profile.gain);
            for (unsigned i = 0; config.valid && i < count; ++i) {
                const auto key = L"BatchEdge" + std::to_wstring(i);
                const auto line = ReadProfileString(key.c_str(), L"", path);
                const auto first = line.find(',');
                const auto last = line.rfind(',');
                ExpressionEdge edge{};
                config.valid = first < last && parse(line.substr(0, first), edge.source) &&
                    parse(line.substr(last + 1), edge.gain);
                if (config.valid) {
                    edge.target = line.substr(first + 1, last - first - 1);
                    config.valid = edge.target.starts_with("FERF_") && !FindChannel(edge.target);
                    config.profile.edges.push_back(std::move(edge));
                }
            }
            if (config.selective) {
                auto& p = config.policies;
                std::uint64_t mapped = 0;
                for (const auto& edge : config.profile.edges) {
                    if (edge.source >= kNativeChannelCount) { config.valid = false; break; }
                    mapped |= UINT64_C(1) << edge.source;
                }
                config.valid = config.valid &&
                    parse(ReadProfileString(L"ReplaceMask", L"", path), p.replace) &&
                    parse(ReadProfileString(L"AdditiveMask", L"", path), p.additive) &&
                    parse(ReadProfileString(L"OrderedTopology", L"", path), config.topology) &&
                    parse(ReadProfileString(L"NeutralIdentity", L"", path), config.neutral) &&
                    p.Valid() && mapped == (p.replace | p.additive) && !config.targetShapeName.empty();
            }
            if (config.valid && config.selective) {
                auto hash = UINT64_C(14695981039346656037);
                const auto word = [&](std::uint64_t value) {
                    for (unsigned i=0; i<8; ++i)
                        hash = (hash ^ ((value >> (8*i)) & 255)) * UINT64_C(1099511628211);
                };
                word(config.topology); word(config.neutral); word(config.policies.replace); word(config.policies.additive);
                word(std::bit_cast<unsigned>(config.profile.gain));
                for (const auto& edge : config.profile.edges) {
                    word(edge.source); word(std::bit_cast<unsigned>(edge.gain));
                    for (unsigned char c : edge.target) word(c);
                    word(0);
                }
                config.fingerprint = hash;
                const auto declared = ReadProfileString(L"ProfileFingerprint", L"", path);
                std::uint64_t expected = 0;
                if (replacement || !declared.empty())
                    config.valid = parse(declared, expected) && expected == hash;
            }
            if (!config.valid) { config.reason = "invalid batch profile"; return config; }
        }
        const auto actor = ReadProfileString(L"TargetActorFormId", L"", path);
        if (actor.empty()) {
            config.valid = false;
            config.reason = "TargetActorFormId is empty";
        } else {
            wchar_t* end = nullptr;
            errno = 0;
            const auto wide = std::wstring(actor.begin(), actor.end());
            const auto value = std::wcstoull(wide.c_str(), &end, 0);
            if (end == wide.c_str() || *end != L'\0' || errno != 0 || value > 0xFFFFFFFFull) {
                config.valid = false;
                config.reason = "TargetActorFormId is not a 32-bit hexadecimal FormID";
            } else {
                config.targetActorFormId = static_cast<std::uint32_t>(value);
            }
        }
        const auto stable = GetPrivateProfileIntW(
            L"Retarget", L"MinimumStableUpdates", 3, path.c_str());
        config.minimumStableUpdates = std::clamp<unsigned>(stable, 1, 100);
        if (config.persistentCommit && (!config.continuousCommit || !config.controlledCommit || !config.write ||
            config.persistentGainPercent < 1 || config.persistentGainPercent > 25)) {
            config.valid = false;
            config.reason = "persistent experiment requires three prior opt-ins and gain 1..25 percent";
        }
        if (config.continuousCommit && (!config.controlledCommit || !config.write)) {
            config.valid = false;
            config.reason = "continuous experiment requires both controlled and write opt-ins";
        }
        if (config.write && !config.enabled) {
            config.valid = false;
            config.reason = "EnableRetargetWrite requires EnableRetargetExecutor=1";
        }
        return config;
    }

    Status Configure(
        const Config& a_config,
        std::uintptr_t a_moduleBase,
        runtime::EvaluatorBackend a_backend) noexcept
    {
        g_runtime.Reset();
        g_runtime.config = a_config;
        g_runtime.moduleBase = a_moduleBase;
        g_runtime.backend = a_backend;
        g_runtime.status.configured = a_config.enabled;
        g_runtime.acquireGeometry = reinterpret_cast<LockFn>(a_moduleBase + 0x1BC3460);
        g_runtime.releaseGeometry = reinterpret_cast<UnlockFn>(a_moduleBase + 0x1BC3490);

        if (!a_config.enabled) {
            g_runtime.status.reason = "disabled";
            return g_runtime.status;
        }
        if (!a_config.valid) {
            g_runtime.status.reason = a_config.reason.empty() ? "invalid configuration" : a_config.reason;
            return g_runtime.status;
        }
        if (a_backend == runtime::EvaluatorBackend::UnknownModified) {
            g_runtime.status.reason = "unknown evaluator backend";
            return g_runtime.status;
        }
        if (a_config.targetActorFormId == 0) {
            g_runtime.status.reason = "TargetActorFormId is required";
            return g_runtime.status;
        }
        if (a_config.proxyRecordName.empty() || !a_config.proxyRecordName.starts_with("FERF_")) {
            g_runtime.status.reason = "proxy record name must be an explicit FERF_ name";
            return g_runtime.status;
        }
        if (FindChannel(a_config.proxyRecordName)) {
            g_runtime.status.reason = "proxy record name collides with a native channel";
            return g_runtime.status;
        }
        const auto* source = FindChannel(a_config.sourceChannelName);
        if (!source) {
            g_runtime.status.reason = "source channel is unknown";
            return g_runtime.status;
        }
        if (!g_runtime.graph.AddMapping({
                .sourceChannel = source->index,
                .targetMorph = a_config.proxyRecordName
            })) {
            g_runtime.status.reason = "could not create proxy graph";
            return g_runtime.status;
        }
        g_runtime.sourceChannel = source->index;
        g_runtime.proxyName = a_config.proxyRecordName.c_str();

        if (a_config.proxyTriPath.empty()) {
            g_runtime.status.shadowReady = a_config.discovery;
            g_runtime.status.reason = a_config.discovery ? "discovery configuration" : "ProxyTriPath is required";
            return g_runtime.status;
        }
        if (!IsUppercaseHex64(a_config.proxyTriSha256)) {
            g_runtime.status.reason = "ProxyTriSha256 must be 64 hexadecimal characters";
            return g_runtime.status;
        }
        std::vector<std::uint8_t> bytes;
        std::string hash;
        if (!ReadBaseDirectoryFile(a_config.proxyTriPath, bytes) ||
            !Sha256Hex(bytes, hash) ||
            _stricmp(hash.c_str(), a_config.proxyTriSha256.c_str()) != 0) {
            g_runtime.status.reason = "proxy TRI path or SHA-256 mismatch";
            return g_runtime.status;
        }
        std::string reason;
        if (!ParseTriResource(bytes, g_runtime.asset, reason)) {
            g_runtime.status.reason = "proxy TRI parse failed: " + reason;
            return g_runtime.status;
        }
        if (g_runtime.asset.vertexCount > kMaxTargetVertices) {
            g_runtime.status.reason = "proxy TRI vertex count exceeds executor capacity";
            return g_runtime.status;
        }
        g_runtime.assetRecord = g_runtime.asset.Find(a_config.proxyRecordName);
        if (!g_runtime.assetRecord) {
            g_runtime.status.reason = "custom record is absent from the proxy TRI";
            return g_runtime.status;
        }
        if (g_runtime.assetRecord->delta.size() != g_runtime.asset.vertexCount * 6) {
            g_runtime.status.reason = "custom record delta extent is invalid";
            return g_runtime.status;
        }
        g_runtime.packedProxy = CompactPrimaryDiff(g_runtime.assetRecord->delta,
            g_runtime.asset.vertexCount, g_runtime.assetRecord->scale);
        if (!g_runtime.packedProxy) {
            g_runtime.status.reason = "proxy TRI DIFF compaction rejected";
            return g_runtime.status;
        }
        if (a_config.strict || a_config.measurement == "MultiProxy") {
            g_runtime.cache = DeltaCache::Compile(a_config.profile, g_runtime.asset, g_runtime.asset.topologyHash);
            if (a_config.selective && (a_backend != runtime::EvaluatorBackend::VerifiedCET ||
                !a_config.requireReset || a_config.discovery || a_config.targetActorFormId != 0x14 ||
                a_config.topology != g_runtime.asset.topologyHash || a_config.neutral != g_runtime.asset.neutralHash ||
                !g_runtime.cache || g_runtime.cache->Size() > kTargetLimit)) {
                g_runtime.status.reason = "selective profile identity mismatch or unsupported target count";
                return g_runtime.status;
            }
            if (!g_runtime.cache || (a_config.write && !a_config.strict)) {
                g_runtime.status.reason = "batch profile binding failed or write requested";
                return g_runtime.status;
            }
            for (std::size_t i = 0; i < g_runtime.cache->Size(); ++i) {
                Runtime::NameProbe probe(g_runtime.cache->Id(i).data());
                if (!probe.Handle() || std::ranges::any_of(g_runtime.batchNames, [&](const auto& prior) {
                        return probe.Handle() == prior.Handle();
                    })) {
                    g_runtime.status.reason = "missing or aliased batch record handle";
                    return g_runtime.status;
                }
                g_runtime.batchNames.push_back(probe);
            }
        }
        g_runtime.assetVertexCount = g_runtime.asset.vertexCount;
        g_runtime.status.assetValid = true;
        g_runtime.status.shadowReady = true;
        g_runtime.resourceLayoutVerified = runtime::VerifyOgResourceChain(a_moduleBase);
        REX::INFO("[FERF] OG resource chain layout fingerprint={}", g_runtime.resourceLayoutVerified ? "PASS" : "UNQUALIFIED");
        REX::INFO("[FERF] retarget asset={} hash={} vertices={} triangles={} record={} ordinal={} "
            "source={} channel={} backend={} targetActor=0x{:X} targetShape={}",
            a_config.proxyTriPath, a_config.proxyTriSha256, g_runtime.asset.vertexCount,
            g_runtime.asset.triangleCount, a_config.proxyRecordName,
            g_runtime.assetRecord->ordinal,
            a_config.sourceChannelName, g_runtime.sourceChannel,
            runtime::BackendName(a_backend), a_config.targetActorFormId,
            a_config.targetShapeName.empty() ? "UNIQUE_VERTEX_DOMAIN" : a_config.targetShapeName);
        REX::INFO("[FERF] OG CPU index source layout fingerprint={}",
            runtime::VerifyOgCpuIndexLayout(g_runtime.moduleBase) ? "PASS" : "UNQUALIFIED");
        // R8 first application is deliberately tied to the audited OG test
        // profile. No general write eligibility or AE support is asserted.
        const auto replacementPilot = [&] {
            const auto& p = a_config.profile;
            const auto& masks = a_config.policies;
            if (p.edges.size() != 2 || p.edges[0].gain != 1 || p.edges[1].gain != 1 ||
                p.edges[0].target != "FERF_Test_Mouth_Open" || p.edges[1].target != "FERF_Test_RUprLipUp") return false;
            const auto a = p.edges[0].source, b = p.edges[1].source;
            const bool semantic = a == 2 && b == 44;
            if (!semantic && !(a == 41 && b == 18)) return false;
            if (semantic && !masks.replace)
                return p.gain == 0.25F && masks.additive == ((1ULL << a) | (1ULL << b));
            return (p.gain == 0.25F || (semantic && p.gain == 1.F)) &&
                masks.replace == (1ULL << a) && masks.additive == (1ULL << b);
        };
        const bool pinnedAsset = a_config.strict ?
            (a_config.selective ? replacementPilot() : PinnedBatch(a_config.profile)) && g_runtime.cache && g_runtime.cache->Size() == 2 &&
            a_config.proxyTriPath == "Meshes/Avatars/Shinano/Head.tri" &&
            _stricmp(hash.c_str(), "e0632ff071a7eff51644275c57f0e5ac2510edd6dfd954b6214924be560d02b2") == 0 :
            _stricmp(hash.c_str(), "31956ffefd623152d2db500afa3115103c41eed7f3b6834ab374842334dacc0f") == 0;
        g_runtime.status.controlledCommitArmed = a_config.write && a_config.controlledCommit &&
            a_config.requireReset && !a_config.discovery && a_config.minimumStableUpdates >= 3 &&
            a_config.targetActorFormId == 0x14 && a_config.targetShapeName == "Shinano_Head" &&
            a_config.proxyRecordName == "FERF_Test_Mouth_Open" && g_runtime.sourceChannel == (a_config.selective && !a_config.profile.edges.empty() ? a_config.profile.edges.front().source : 41) &&
            pinnedAsset &&
            g_runtime.resourceLayoutVerified && a_backend == runtime::EvaluatorBackend::VerifiedCET;
        if (a_config.strict && !g_runtime.status.controlledCommitArmed) {
            g_runtime.status.shadowReady = false;
            g_runtime.status.reason = "strict batch qualification rejected";
            return g_runtime.status;
        }
        g_runtime.status.continuousCommitArmed = g_runtime.status.controlledCommitArmed && a_config.continuousCommit;
        g_runtime.status.persistentCommitArmed = g_runtime.status.continuousCommitArmed && a_config.persistentCommit;
        g_runtime.controlled = ControlledCommitSession(g_runtime.status.continuousCommitArmed, g_runtime.status.persistentCommitArmed);
        // Require a successful PostLoadGame/NewGame notification before any
        // persistent application. Listener failure leaves this gate closed.
        if (a_config.measurement == "SingleProxy" && !g_runtime.status.persistentCommitArmed) {
            g_runtime.status.shadowReady = false;
            g_runtime.status.reason = "single proxy measurement requires qualified persistent mode";
            return g_runtime.status;
        }
        g_runtime.status.continuousObservation = g_runtime.status.persistentCommitArmed ||
            a_config.measurement == "Shadow" || a_config.measurement == "NativeBaseline" || g_runtime.cache.has_value();
        if (a_config.strict || g_runtime.status.continuousObservation) { g_runtime.loadBlocked.store(true); }
        g_runtime.status.reason = a_config.strict && a_config.selective ? "R14 replacement armed; pinned OG feature route only" :
            a_config.strict ? "R12 strict batch armed; pinned OG feature route only" :
            g_runtime.status.persistentCommitArmed ?
            "R10 persistent experimental pilot armed; general write qualification false" :
            g_runtime.status.continuousCommitArmed ?
            "R9 bounded repeated experiment armed; general write qualification false" :
            g_runtime.status.controlledCommitArmed ?
            "R8 isolated one-shot experiment armed; general write qualification false" :
            "shadow-only; controlled commit not armed";
        REX::INFO("[FERF] controlledCommitArmed={} continuousCommitArmed={} persistentCommitArmed={} processBudget={} gainPercent={} featureOnly=true captureOnly={}",
            g_runtime.status.controlledCommitArmed, g_runtime.status.continuousCommitArmed, g_runtime.status.persistentCommitArmed,
            g_runtime.controlled.Budget(), a_config.strict ? static_cast<unsigned>(100.F * a_config.profile.gain) : g_runtime.status.persistentCommitArmed ? a_config.persistentGainPercent : 5,
            !g_runtime.status.continuousObservation);
        return g_runtime.status;
    }

    void RecordNativeCommit(std::uint64_t ns) noexcept
    {
        counters[static_cast<unsigned>(Stage::Commit)].Add(ns);
    }

    bool NeedsRuntimeUpdate(void* node) noexcept
    {
        Timer admission{Stage::Admission};
        if (!g_runtime.status.continuousObservation) { return false; }
        // Nesting must be accounted for even if the nested node is not ours.
        if (t_updateDepth) { return true; }
        if (!node || g_runtime.loadBlocked.load() || g_runtime.stickyWriteDisabled.load()) { return false; }
        if (g_runtime.config.targetActorFormId == 0x14 && g_runtime.config.measurement != "Legacy") {
            auto* player = RE::PlayerCharacter::GetSingleton();
            return player && player->GetFaceNodeSkinned() == node;
        }
        auto* form = RE::TESForm::GetFormByID(g_runtime.config.targetActorFormId);
        auto* ref = form && form->IsActor() ? form->IsReference() : nullptr;
        return ref && ref->GetFaceNodeSkinned() == node;
    }

    bool BeginUpdate(void* a_node, std::uint64_t captureEpoch, diagnostics::TraceEvent& witness) noexcept
    {
        if (++t_updateDepth != 1) {
            if (g_runtime.config.strict && t_update.target && t_update.node == a_node) {
                t_update.targetAmbiguous = true;
                if (t_dispatch.numeric.substituted || g_runtime.pendingNode.load())
                    g_runtime.stickyWriteDisabled.store(true);
            }
            return false;
        }
        t_update = {};
        t_dispatch = {};
        if (!g_runtime.status.configured) { return false; }
        t_update.active = true;
        t_update.captureEpoch = captureEpoch;
        Timer lookup{Stage::Eligibility};
        t_update.updateStart = lookup.start;
        t_update.lifecycleEpoch = g_runtime.lifecycleEpoch.load();
        t_update.node = a_node;
        auto* form = RE::TESForm::GetFormByID(g_runtime.config.targetActorFormId);
        auto* ref = form && form->IsActor() ? form->IsReference() : nullptr;
        auto* faceNode = ref ? ref->GetFaceNodeSkinned() : nullptr;
        t_update.target = faceNode && a_node == faceNode;
        if (!t_update.target) lookup.stage = Stage::Count;
        lookup.Stop();
        if (g_runtime.config.measurement == "NativeBaseline") {
            t_update.active = false;
            return false;
        }
        if (ref) {
            const auto* actor = static_cast<RE::Actor*>(ref);
            t_update.actorIdentity = reinterpret_cast<std::uintptr_t>(actor);
            t_update.actor = actor->GetFormID();
            t_update.race = actor->race ? actor->race->GetFormID() : 0;
            if (t_update.target && g_runtime.resourceLayoutVerified && !g_runtime.loadBlocked.load() &&
                VerifyFingerprint()) {
                t_update.declared = FindDeclaredPart(reinterpret_cast<std::uintptr_t>(actor->GetObjectReference()));
            }
        }
        if (!captureEpoch) return false;
        witness.site = diagnostics::Site::TargetUpdate;
        witness.node = reinterpret_cast<std::uintptr_t>(a_node);
        witness.shape = reinterpret_cast<std::uintptr_t>(faceNode);
        witness.geometry = reinterpret_cast<std::uintptr_t>(form);
        witness.base = (static_cast<std::uint64_t>(t_update.actor) << 32) | t_update.race;
        witness.count = g_runtime.config.targetActorFormId;
        witness.flag = !form ? 2 : !ref ? 3 : !faceNode ? 4 : !t_update.target ? 5 : 1;
        return true;
    }

    void OnUnobservedUpdate(void* node) noexcept
    {
        // Only the pending target matters. Pointer used as a token, never
        // dereferenced. A capture gap cannot become repeated-write evidence.
        if ((!g_runtime.status.continuousCommitArmed && !g_runtime.config.strict) || !node ||
            g_runtime.pendingNode.load() != reinterpret_cast<std::uintptr_t>(node)) { return; }
        const std::unique_lock lock(g_runtime.bindingMutex, std::try_to_lock);
        if (lock) {
            if (g_runtime.pendingNode.load() != reinterpret_cast<std::uintptr_t>(node)) { return; }
            g_runtime.controlled.Interrupt();
            if (g_runtime.controlled.State() == ControlledState::Interrupted) g_runtime.stickyWriteDisabled.store(true);
            g_runtime.priorReadyEpoch = 0;
            g_runtime.priorReadyCapture = 0;
        } else { g_runtime.stickyWriteDisabled.store(true); }
        auto expected = reinterpret_cast<std::uintptr_t>(node);
        g_runtime.pendingNode.compare_exchange_strong(expected, 0);
    }

    void EndUpdate() noexcept
    {
        if (--t_updateDepth != 0) { return; }
        if (t_update.target) {
            const auto ns = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - t_update.updateStart).count());
            g_runtime.targetTimedUpdates.fetch_add(1);
            g_runtime.targetUpdateTotalNs.fetch_add(ns);
            auto maximum = g_runtime.targetUpdateMaxNs.load();
            while (ns > maximum && !g_runtime.targetUpdateMaxNs.compare_exchange_weak(maximum, ns)) {}
            counters[static_cast<unsigned>(Stage::Inclusive)].Add(ns);
        }
        if (t_update.target && (!t_update.bindingObserved || t_update.targetAmbiguous)) {
            const std::unique_lock lock(g_runtime.bindingMutex, std::try_to_lock);
            if (lock && t_update.lifecycleEpoch == g_runtime.lifecycleEpoch.load()) {
                g_runtime.binding.Invalidate();
                g_runtime.priorReadyEpoch = 0;
            }
        }
        if (g_runtime.config.strict && t_update.target && !t_update.controlledProcessed) {
            ++g_runtime.rejects[static_cast<unsigned>(diagnostics::BatchRejectReason::MissingEvaluator)];
        }
        if ((g_runtime.status.continuousCommitArmed || g_runtime.config.strict) &&
            (!t_update.controlledProcessed || t_update.targetAmbiguous)) {
            OnUnobservedUpdate(t_update.node);
        }
        t_dispatch = {};
        t_update = {};
    }

    bool BeginPart(void* a_shape, diagnostics::TraceEvent& witness) noexcept
    {
        if (t_updateDepth != 1 || !t_update.active) { return false; }
        // Reset the part-local witness on every resolver, including rejections.
        // A matching vertex domain is allowed for read-only basis evidence only.
        t_update.resolvedMorphData = nullptr;
        t_update.resolverChain = {};
        t_update.currentShape = nullptr;
        t_update.basisShape = nullptr;
        t_update.decodeGeometry = nullptr;
        t_update.decodeEvaluatorEntries = 0;
        t_update.decodeBackendMatch = false;
        t_update.resetEntered = false;
        t_update.commitOpen = false;
        t_update.commitObserved = false;
        t_update.commitReturned = false;
        t_update.basisValid = false;
        t_update.basisMismatch = false;
        t_update.basisMask = 0;
        t_update.basisBase = 0;
        t_update.basisStride = 0;
        witness.site = diagnostics::Site::TargetPart;
        witness.node = reinterpret_cast<std::uintptr_t>(t_update.node);
        witness.shape = reinterpret_cast<std::uintptr_t>(a_shape);
        if (t_update.target) { witness.flag |= 1; }
        if (!a_shape) { witness.flag |= 32; return true; }
        auto* shape = static_cast<RE::BSTriShape*>(a_shape);
        const auto* rawName = shape->name.c_str();
        const auto name = rawName ? std::string_view(rawName) : std::string_view{};
        const bool domain = g_runtime.status.assetValid &&
            g_runtime.assetVertexCount && shape->numVertices == g_runtime.assetVertexCount;
        const bool matches = g_runtime.config.targetShapeName.empty() ? domain :
            name == g_runtime.config.targetShapeName;
        witness.count = shape->numVertices;
        if (matches) { witness.flag |= 2; }
        if (domain) {
            witness.flag |= 4;
            t_update.basisShape = a_shape;
        }
        if (t_update.captureEpoch) {
            // Three numeric columns carry at most 24 UTF-8 bytes, no new CSV schema.
            std::array<std::uint64_t, 3> nameBytes{};
            const auto length = std::min(name.size(), sizeof(nameBytes));
            if (length) { std::memcpy(nameBytes.data(), name.data(), length); }
            witness.base = nameBytes[0];
            witness.resourceArgument = nameBytes[1];
            witness.auxiliary = nameBytes[2];
            if (name.size() > sizeof(nameBytes)) { witness.flag |= 8; }
            if (!rawName) { witness.flag |= 64; }
        }
        if (t_update.target && matches && domain) {
            if (t_update.selectedShape && t_update.selectedShape != a_shape) {
                t_update.targetAmbiguous = true;
            } else {
                t_update.selectedShape = a_shape;
                ++t_update.targetCandidates;
                t_update.currentShape = a_shape;
            }
        }
        if (t_update.targetAmbiguous) { witness.flag |= 16; }
        return true;
    }

    void EndPart(void* morphData) noexcept
    {
        if (t_updateDepth == 1) {
            t_update.resolvedMorphData = morphData;
            if (t_update.currentShape && !t_update.targetAmbiguous && !g_runtime.loadBlocked.load() &&
                t_update.lifecycleEpoch == g_runtime.lifecycleEpoch.load() && VerifyFingerprint()) {
                t_update.resolverChain = ReadResourceChain(t_update.node, t_update.currentShape, morphData);
            }
        }
    }

    void OnReset(void* a_shape) noexcept
    {
        if (t_updateDepth != 1) { return; }
        if (t_update.basisShape && a_shape == t_update.basisShape) {
            t_update.resetEntered = true;
            t_update.basisValid = false;
            t_update.basisMismatch = false;
            t_update.basisMask = 0;
            t_update.basisBase = 0;
            t_update.basisStride = 0;
        }
    }

    void OnCommitBegin(void* a_geometry) noexcept
    {
        if (t_updateDepth != 1) { return; }
        t_update.commitOpen = t_update.basisShape && a_geometry == t_update.basisShape && t_update.resetEntered;
        t_update.commitObserved = t_update.commitOpen;
    }

    void OnCommitReturn(void* a_geometry) noexcept
    {
        if (t_updateDepth != 1) { return; }
        if (t_update.commitOpen && a_geometry == t_update.basisShape) {
            t_update.commitReturned = true;
            t_update.basisValid = !t_update.basisMismatch && t_update.basisMask == 7 &&
                t_update.basisStride >= 6 && t_update.basisStride <= 60;
        }
        t_update.commitOpen = false;
    }

    void OnBasisWriter(
        unsigned a_axis,
        void* a_destination,
        std::size_t a_destinationStride,
        const void* a_source,
        std::size_t a_sourceStride,
        std::size_t a_count) noexcept
    {
        if (t_updateDepth != 1) { return; }
        if (!t_update.commitOpen || a_axis > 2 || !g_runtime.status.assetValid ||
            a_count != g_runtime.assetVertexCount || a_sourceStride != 12 ||
            a_destinationStride < 6 || a_destinationStride > 60 || a_destinationStride % 2 != 0 ||
            !a_destination || !a_source) {
            return;
        }
        const auto base = reinterpret_cast<std::uintptr_t>(a_destination) - a_axis * 2;
        if (t_update.basisBase && t_update.basisBase != base) {
            t_update.basisMismatch = true;
            return;
        }
        if (t_update.basisStride && t_update.basisStride != a_destinationStride) {
            t_update.basisMismatch = true;
            return;
        }
        t_update.basisBase = base;
        t_update.basisStride = a_destinationStride;
        for (std::size_t vertex = 0; vertex < a_count; ++vertex) {
            float expectedSource = 0.0F;
            std::uint16_t actual = 0;
            std::memcpy(&expectedSource, static_cast<const std::uint8_t*>(a_source) + vertex * a_sourceStride,
                sizeof(expectedSource));
            std::memcpy(&actual, static_cast<const std::uint8_t*>(a_destination) + vertex * a_destinationStride,
                sizeof(actual));
            if (!std::isfinite(expectedSource) || actual != PackOgBasis(expectedSource)) {
                t_update.basisMismatch = true;
                return;
            }
            t_update.basisExpected[vertex * 3 + a_axis] = actual;
        }
        t_update.basisMask |= 1u << a_axis;
    }

    std::uint8_t OnDynamicCopy(void* source, void*, std::uint32_t count, std::uint32_t stride,
                               diagnostics::TraceEvent& witness) noexcept
    {
        // No proxy record, input weight, or target-name match is needed for this
        // locked read-only comparison. Domain-only matches are NOT actor binding.
        if (t_updateDepth != 1 || !t_update.active) { return 3; }
        witness.node = reinterpret_cast<std::uintptr_t>(t_update.node);
        witness.shape = reinterpret_cast<std::uintptr_t>(t_update.basisShape);
        witness.dispatchGeometry = reinterpret_cast<std::uintptr_t>(t_update.decodeGeometry);
        witness.morphData = reinterpret_cast<std::uintptr_t>(t_update.resolvedMorphData);
        witness.auxiliary = (t_update.target ? 1u : 0u) |
            (t_update.currentShape && !t_update.targetAmbiguous ? 2u : 0u);
        witness.geometry = t_update.basisMask;
        if (!t_update.basisShape) { return 4; }
        if (!t_update.resetEntered) { return 5; }
        if (!t_update.commitReturned) { return 6; }
        if (!t_update.basisValid) { return 7; }
        if (t_update.decodeGeometry != t_update.basisShape) { return 8; }
        if (t_update.decodeEvaluatorEntries != 1) { return 9; }
        if (!t_update.decodeBackendMatch) { return 10; }
        const auto result = [&](std::uint8_t flag) {
            t_dispatch.decodeBasis = flag == 1 ? 1 : 2;
            return flag;
        };
        if (!source || reinterpret_cast<std::uintptr_t>(source) != t_update.basisBase) { return result(11); }
        if (count != g_runtime.assetVertexCount) { return result(12); }
        if (stride != t_update.basisStride) { return result(13); }
        const auto* positions = static_cast<const std::uint8_t*>(source);
        for (std::size_t vertex = 0; vertex < count; ++vertex) {
            std::array<std::uint16_t, 3> packed{};
            std::memcpy(packed.data(), positions + vertex * stride, sizeof(packed));
            if (!std::equal(packed.begin(), packed.end(), t_update.basisExpected.begin() + vertex * 3)) {
                return result(14);
            }
        }
        if (t_dispatch.active && t_dispatch.geometry == t_update.decodeGeometry && t_dispatch.proxyRecord &&
            !g_runtime.loadBlocked.load() && t_update.lifecycleEpoch == g_runtime.lifecycleEpoch.load()) {
            // Native evaluator holds the dynamic geometry lock here. Only bounded
            // memory reads; do not acquire holder locks or call engine APIs.
            t_dispatch.lockedChain = ReadResourceChain(t_update.node, t_dispatch.geometry, t_dispatch.morphData);
            t_dispatch.lockedAnchor = ReadRecordAnchor(t_dispatch.morphData, t_dispatch.proxyRecord);
            t_dispatch.lockedSample = CheckBatchRecords(false);
        }
        return result(1);
    }

    void OnDecoded(void* destination, std::uint32_t count) noexcept
    {
        if (t_updateDepth != 1 || !t_dispatch.active || !NativeOracleAdmitted(
            t_dispatch.prefixMatch, t_dispatch.actualAuxEligible, t_dispatch.decodeBasis == 1,
            t_dispatch.lockedSample, t_dispatch.evaluatorEntries)) { return; }
        auto& n = t_dispatch.numeric;
        if (n.prepare) { n.prepare = 6; return; }
        n.prepare = 5;
        if (!destination || count != g_runtime.assetVertexCount || !count || count > kMaxTargetVertices ||
            t_dispatch.evaluatorEntries != 1 || !t_dispatch.actualAuxEligible ||
            g_runtime.loadBlocked.load() || t_update.lifecycleEpoch != g_runtime.lifecycleEpoch.load() ||
            std::fegetround() != FE_TONEAREST) { return; }
        n.temporary = reinterpret_cast<std::uintptr_t>(destination);
        n.components = count * 3;
        auto native = std::span(t_nativeXYZ).first(n.components);
        auto actual = std::span(t_actualXYZ).first(n.components);
        if (!ReadBytes(n.temporary, actual.data(), actual.size_bytes())) { n.prepare = 4; return; }
        Timer basis{Stage::Basis};
        for (std::size_t i = 0; i < native.size(); ++i) {
            native[i] = DecodeOgBasis(t_update.basisExpected[i]);
            if (std::bit_cast<std::uint32_t>(native[i]) != std::bit_cast<std::uint32_t>(actual[i])) {
                n.prepare = 2; return;
            }
        }
        basis.Stop();
        Timer oracle{Stage::Oracle};
        if (!t_dispatch.entryChain.SameIdentity(t_dispatch.lockedChain) ||
            !t_dispatch.entryAnchor.valid || t_dispatch.entryAnchor != t_dispatch.lockedAnchor) {
            n.prepare = 5; return;
        }
        const bool selective = g_runtime.config.selective;
        auto filtered = std::span(t_filtered).first(native.size());
        auto scalar = std::span(t_scalar).first(native.size());
        std::array<std::uint64_t, kNativeChannelCount> names{};
        unsigned slot = 0;
        if (selective) {
            if (!t_dispatch.completeResolution || !t_dispatch.prefixMatch || !t_dispatch.actualAuxEligible) return;
            proof.basis = NumericHash(native);
            std::ranges::copy(native, filtered.begin());
            std::ranges::copy(native, scalar.begin());
        }
        const auto apply = [&](std::uintptr_t address, float weight, std::span<float> output) {
            NativeRecord rec;
            float scale = 0;
            std::uint32_t present = 0;
            if (!ReadNativeRecord(address, rec) || !rec.supported || rec.modelVertices != count ||
                rec.runs > count / 4 || !ReadRaw(address + 0x28, scale) ||
                !ReadRaw(address + 0x20, present) || !present) { return std::uint8_t{3}; }
            const auto size = static_cast<std::size_t>(rec.packedVertices) * 6 + rec.runs;
            if (!size || size > t_packedScratch.size() || !ReadBytes(rec.data, t_packedScratch.data(), size)) {
                return std::uint8_t{4};
            }
            NativeRecord after;
            float scaleAfter = 0;
            std::uint32_t presentAfter = 0;
            if (!ReadNativeRecord(address, after) || !after.supported || after.data != rec.data ||
                after.nameHandle != rec.nameHandle || after.type != rec.type || after.modelVertices != rec.modelVertices ||
                after.packedVertices != rec.packedVertices || after.runs != rec.runs ||
                !ReadRaw(address + 0x28, scaleAfter) || std::bit_cast<std::uint32_t>(scale) != std::bit_cast<std::uint32_t>(scaleAfter) ||
                !ReadRaw(address + 0x20, presentAfter) || present != presentAfter) { return std::uint8_t{5}; }
            const auto payload = std::span(t_packedScratch).first(size);
            if (address == t_dispatch.proxyRecord && (!g_runtime.packedProxy ||
                !g_runtime.packedProxy->Matches(rec.modelVertices, rec.packedVertices, rec.runs, scale, payload))) {
                return std::uint8_t{5};
            }
            if (selective) {
                const auto source = t_dispatch.resolved.sources[slot];
                const auto policy = g_runtime.config.policies;
                auto& selection = t_dispatch.selection;
                for (unsigned j=0; j<slot; ++j) if (names[j] == rec.nameHandle) return std::uint8_t{5};
                for (const auto& name : g_runtime.batchNames)
                    if (name.Handle() == rec.nameHandle) return std::uint8_t{5};
                proof.slots[slot] = {source, slot, address, rec.nameHandle, std::bit_cast<unsigned>(weight),
                    rec.type, std::bit_cast<unsigned>(scale), rec.data, rec.modelVertices, rec.packedVertices,
                    rec.runs, size, NumericHash(payload)};
                names[slot++] = rec.nameHandle;
                if (!selection.Add(source, policy, t_dispatch.batch)) return std::uint8_t{5};
                if ((selection.preserved >> source) & 1)
                    if (!ApplyOgDiff(filtered, payload, rec.modelVertices, rec.packedVertices, rec.runs, scale, weight))
                        return std::uint8_t{7};
                if (!(policy.replace & (UINT64_C(1) << source)) || !weight ||
                    !(t_dispatch.batch.contributing & (UINT64_C(1) << source)))
                    if (!ScalarRecord(scalar, payload, rec.packedVertices, rec.runs, scale, weight))
                        return std::uint8_t{7};
            }
            return ApplyOgDiff(output, payload, rec.modelVertices, rec.packedVertices, rec.runs, scale, weight) ?
                std::uint8_t{10} : std::uint8_t{7};
        };
        for (std::size_t i = 0; i < t_dispatch.resolved.count; ++i) {
            n.prepare = apply(t_dispatch.resolved.records[i], t_dispatch.resolved.weights[i], native);
            if (n.prepare != 10) { return; }
        }
        if (selective) {
            if (!t_dispatch.selection.Complete(g_runtime.config.policies, t_dispatch.batch) ||
                std::memcmp(filtered.data(), scalar.data(), filtered.size_bytes())) { n.prepare = 7; return; }
            if (t_update.captureEpoch || g_runtime.config.strict) t_dispatch.filteredHash = NumericHash(filtered);
        }
        // Native result is complete even when the source channel was omitted or
        // explicitly zero. Never manufacture a proxy record/weight for diagnosis.
        n.prepare = 10;
        oracle.Stop();
        if (g_runtime.cache) return;
        Timer composition{Stage::Composition};
        n.proxyStatus = SelectProxyShadow(t_dispatch.proxy.state, t_dispatch.planBuilt);
        if (n.proxyStatus != ProxyShadowStatus::Prepared) { return; }
        auto merged = std::span(t_mergedXYZ).first(n.components);
        std::copy(native.begin(), native.end(), merged.begin());
        const auto status = apply(t_dispatch.proxyRecord, t_dispatch.proxy.weight, merged);
        if (status != 10) {
            n.proxyStatus = ProxyShadowStatus::Failed;
            n.proxyError = status;
        }
    }

    // Sample the native recursive lock without acquiring or releasing it.
    // OG lock owner +178, recursion +17C, buffer +180.
    bool ReadCommitLock(void* geometry, std::uint32_t& owner, std::uint32_t& depth) noexcept
    {
        const auto g = reinterpret_cast<std::uintptr_t>(geometry);
        return g && ReadRaw(g + 0x178, owner) && ReadRaw(g + 0x17C, depth) &&
            owner == GetCurrentThreadId() && depth > 0;
    }

    bool CurrentCommitDomain(void* geometry) noexcept
    {
        const auto g = reinterpret_cast<std::uintptr_t>(geometry);
        std::uintptr_t buffer = 0;
        std::uint16_t vertices = 0;
        std::uint64_t desc = 0;
        return g && geometry == t_dispatch.geometry && geometry == t_update.basisShape &&
            ReadRaw(g + 0x180, buffer) && buffer == t_update.basisBase &&
            ReadRaw(g + 0x164, vertices) && vertices * 3u == t_dispatch.numeric.components &&
            ReadRaw(g + 0x150, desc) && ((desc >> 2) & 0x3C) == t_update.basisStride &&
            t_update.basisStride >= 6 && t_update.basisStride <= 60 &&
            t_update.lifecycleEpoch == g_runtime.lifecycleEpoch.load() && !g_runtime.loadBlocked.load();
    }

    bool BeginNumericCommit(void* geometry, const void* xyz, std::uint8_t flag, bool feature,
                            diagnostics::TraceEvent& witness) noexcept
    {
        if (t_updateDepth != 1 || !t_dispatch.active || geometry != t_dispatch.geometry) { return false; }
        auto& n = t_dispatch.numeric;
        witness.site = diagnostics::Site::NumericFloat;
        witness.dispatchGeometry = reinterpret_cast<std::uintptr_t>(geometry);
        witness.morphData = reinterpret_cast<std::uintptr_t>(t_dispatch.morphData);
        witness.node = reinterpret_cast<std::uintptr_t>(t_update.node);
        witness.count = n.components;
        witness.geometry = reinterpret_cast<std::uintptr_t>(xyz);
        witness.flag = n.prepare;
        ++n.commits;
        if (n.commits != 1) {
            if (n.substituted) { g_runtime.stickyWriteDisabled.store(true); n.controlled = ControlledResult::Failed; }
            if (n.owned.status != OwnedCommitStatus::NotAttempted) { n.owned.status = OwnedCommitStatus::InvalidContext; }
            n.floating = witness.flag = 6; return true;
        }
        n.floating = n.prepare;
        if (n.prepare != 10) { return true; }
        if (reinterpret_cast<std::uintptr_t>(xyz) != n.temporary ||
            t_update.lifecycleEpoch != g_runtime.lifecycleEpoch.load() || g_runtime.loadBlocked.load()) {
            n.floating = witness.flag = 5; return true;
        }
        auto actual = std::span(t_actualXYZ).first(n.components);
        const auto native = std::span(t_nativeXYZ).first(n.components);
        const auto merged = std::span(t_mergedXYZ).first(n.components);
        if (!ReadBytes(n.temporary, actual.data(), actual.size_bytes())) {
            n.floating = witness.flag = 4; return true;
        }
        if (t_update.captureEpoch) {
            witness.base = NumericHash(native);
            witness.auxiliary = NumericHash(actual);
        }
        if (n.proxyStatus == ProxyShadowStatus::Prepared) { witness.resourceArgument = NumericHash(merged); }
        for (std::size_t i = 0; i < native.size(); ++i) {
            witness.shape += std::bit_cast<std::uint32_t>(native[i]) != std::bit_cast<std::uint32_t>(actual[i]);
        }
        n.floating = witness.flag = witness.shape == 0 ? 1 : 8;
        if (g_runtime.cache) {
            n.featureCommit = feature;
            if (g_runtime.config.strict)
                t_dispatch.evidence.native = t_update.captureEpoch ? witness.auxiliary : NumericHash(actual);
            if ((g_runtime.config.strict && flag) || n.floating != 1 || !t_dispatch.topologyMatch || !CurrentCommitDomain(geometry) ||
                std::fegetround() != FE_TONEAREST || !ReadCommitLock(geometry, n.lockOwner, n.lockDepthBefore)) return true;
            if (g_runtime.config.strict && n.lockDepthBefore != 1) return true;
            t_dispatch.lockChecked = true;
            if (!CheckBatchRecords(false)) return true;
            t_dispatch.recordsChecked = true;
            auto owned = std::span(t_ownedXYZ).first(n.components);
            Timer composition{Stage::Composition};
            const bool selective = g_runtime.config.selective;
            if (selective && (!feature || flag || n.lockDepthBefore != 1)) return true;
            if (!g_runtime.cache->Compose(t_dispatch.batch, selective ? std::span(t_filtered).first(n.components) : actual, owned)) return true;
            composition.Stop();
            Timer reference{Stage::Reference};
            if (!g_runtime.cache->Reference(t_dispatch.batch, selective ? std::span(t_scalar).first(n.components) : native, merged)) return true;
            reference.Stop();
            Timer evidenceTimer{Stage::Witness};
            auto& b = t_dispatch.evidence;
            const bool capture = selective && t_update.captureEpoch;
            if (capture) b.native = witness.auxiliary;
            if (g_runtime.config.strict || capture) {
                b.production = n.ownedFloatHash = NumericHash(owned);
                b.reference = NumericHash(merged);
            }
            std::uint64_t packed = 0xCBF29CE484222325ull;
            for (std::size_t i = 0; i < n.components; ++i) {
                b.floatMismatch += std::bit_cast<std::uint32_t>(owned[i]) != std::bit_cast<std::uint32_t>(merged[i]);
                const auto bits = PackOgBasis(owned[i]);
                b.packedMismatch += bits != PackOgBasis(merged[i]);
                if (!g_runtime.config.strict && !capture) continue;
                n.owned.changedPacked += bits != PackOgBasis(native[i]);
                for (unsigned j = 0; j < 2; ++j)
                    packed = (packed ^ static_cast<std::uint8_t>(bits >> (8*j))) * 0x100000001B3ull;
            }
            if (b.floatMismatch || b.packedMismatch) return true;
            if (selective) t_dispatch.candidatePacked = packed;
            n.ownedPackedHash = packed;
            t_dispatch.matched = true;
            if (!g_runtime.config.strict) return true;
            if (t_dispatch.planBuilt) {
                n.proxyStatus = ProxyShadowStatus::Prepared;
                n.owned.status = OwnedCommitStatus::Prepared;
            } else t_dispatch.fallbackLock = true;
            return true;
        }
        if (g_runtime.status.controlledCommitArmed && n.proxyStatus != ProxyShadowStatus::Prepared) {
            t_dispatch.fallbackLock = CurrentCommitDomain(geometry) &&
                ReadCommitLock(geometry, n.lockOwner, n.lockDepthBefore) && n.lockDepthBefore == 1;
        }
        // R7: compute from the actual native Float32 snapshot using immutable
        // FERF-owned compacted TRI data. Do not read the borrowed proxy here.
        if (n.proxyStatus == ProxyShadowStatus::Prepared) {
            n.featureCommit = feature;
            n.owned.status = OwnedCommitStatus::InvalidContext;
            if (flag != 0 || !t_dispatch.topologyMatch || !g_runtime.packedProxy ||
                t_dispatch.proxy.state != ProxyInputState::Positive || !t_dispatch.planBuilt) { return true; }
            if (n.floating != 1) { n.owned.status = OwnedCommitStatus::NativeMismatch; return true; }
            if (!ReadCommitLock(geometry, n.lockOwner, n.lockDepthBefore)) {
                n.owned.status = OwnedCommitStatus::LockMismatch; return true;
            }
            if (!CurrentCommitDomain(geometry) || std::fegetround() != FE_TONEAREST) {
                n.owned.status = OwnedCommitStatus::ContextChanged; return true;
            }
            auto owned = std::span(t_ownedXYZ).first(n.components);
            Timer preparation{Stage::Owned};
            n.owned = CompareOwnedCommit(actual, merged, owned, *g_runtime.packedProxy, t_dispatch.proxy.weight);
            if (n.owned.status == OwnedCommitStatus::Exact) {
                n.ownedFloatHash = NumericHash(owned);
                std::uint64_t packedHash = 0xCBF29CE484222325ull;
                for (float value : owned) {
                    const auto bits = PackOgBasis(value);
                    for (unsigned i = 0; i < 2; ++i) {
                        packedHash = (packedHash ^ static_cast<std::uint8_t>(bits >> (8*i))) * 0x100000001B3ull;
                    }
                }
                n.ownedPackedHash = packedHash;
                n.owned.status = OwnedCommitStatus::Prepared;
            }
        }
        return true;
    }

    ObservedBinding CurrentBindingToken() noexcept
    {
        const auto& chain = t_dispatch.entryChain;
        const auto& anchor = t_dispatch.entryAnchor;
        return {{reinterpret_cast<std::uintptr_t>(t_update.node),
            reinterpret_cast<std::uintptr_t>(t_dispatch.geometry), chain.container, chain.extra, chain.holder,
            chain.link, chain.middle, chain.owner, chain.morphData, chain.nodeResource, chain.animation,
            anchor.table, anchor.primary, anchor.count, t_dispatch.proxyRecord, anchor.payload,
            t_dispatch.topology.renderer, t_dispatch.topology.indexBuffer, t_dispatch.topology.data, t_update.basisBase,
            t_update.actorIdentity}};
    }

    unsigned VerifyReplacement(void* geometry, bool before) noexcept
    {
        const auto& d = t_dispatch;
        const auto& n = d.numeric;
        const auto& plan = d.batch;
        auto* actor = RE::PlayerCharacter::GetSingleton();
        if (!actor || reinterpret_cast<std::uintptr_t>(static_cast<RE::Actor*>(actor)) != t_update.actorIdentity ||
            actor->GetFaceNodeSkinned() != t_update.node ||
            FindDeclaredPart(reinterpret_cast<std::uintptr_t>(actor->GetObjectReference())) != t_update.declared)
            return 1;
        if (!CurrentCommitDomain(geometry) || !d.lockedChain.SameIdentity(
            ReadResourceChain(t_update.node, geometry, d.morphData))) return 2;
        std::array<unsigned, kNativeChannelCount> ids{};
        std::array<float, kNativeChannelCount> weights{};
        const auto count = d.inputCount;
        if (!count || count > ids.size() || !ReadBytes(d.indices, ids.data(), count*sizeof(unsigned)) ||
            !ReadBytes(d.weights, weights.data(), count*sizeof(float))) return 3;
        std::uint64_t seen = 0;
        for (unsigned i=0; i<count; ++i) {
            if (ids[i] >= kNativeChannelCount || (seen & (1ULL << ids[i])) ||
                std::bit_cast<unsigned>(weights[i]) != std::bit_cast<unsigned>(d.sourceWeights[ids[i]])) return 3;
            seen |= 1ULL << ids[i];
        }
        ResolvedInputs now;
        if (seen != plan.present || !ResolveInputs(d.morphData, count, ids.data(), weights.data(), now) ||
            !now.auxiliarySupported || !now.recordsSupported || !now.count || now.count != d.resolved.count ||
            now.count != d.selection.count || now.count != d.actualCount) return 4;
        Selection selection{};
        for (unsigned i=0; i<now.count; ++i) {
            const auto source = now.sources[i];
            std::uintptr_t address = 0, aux = 0;
            unsigned bits = 0;
            if (!selection.Add(source, g_runtime.config.policies, plan) ||
                !ReadRaw(d.evalRecords + i*sizeof(address), address) || address != now.records[i] ||
                !ReadRaw(d.evalWeights + i*sizeof(bits), bits) || bits != std::bit_cast<unsigned>(now.weights[i]) ||
                (d.evalAux && (!ReadRaw(d.evalAux + i*sizeof(aux), aux) || aux))) return 5;
            NativeRecord rec;
            unsigned scale = 0, present = 0;
            if (!ReadNativeRecord(address, rec) || !rec.supported ||
                !ReadRaw(address+0x28,scale) || !ReadRaw(address+0x20,present) || !present) return 6;
            const auto size = std::size_t(rec.packedVertices)*6 + rec.runs;
            if (!size || size > t_packedScratch.size() || !ReadBytes(rec.data,t_packedScratch.data(),size)) return 7;
            const diagnostics::SlotProof slot{source, i, address, rec.nameHandle, bits, rec.type, scale,
                rec.data, rec.modelVertices, rec.packedVertices, rec.runs, size,
                NumericHash(std::span(t_packedScratch).first(size))};
            if (slot != proof.slots[i]) return 8;
        }
        if (selection.replaced != d.selection.replaced || selection.preserved != d.selection.preserved ||
            !selection.Complete(g_runtime.config.policies,plan)) return 9;
        if (before) {
            const auto stride = t_update.basisStride;
            const auto vertices = n.components/3;
            if (!proof.basis || !ReadBytes(t_update.basisBase,t_numericPacked.data(),vertices*stride)) return 10;
            for (unsigned i=0; i<vertices; ++i)
                if (std::memcmp(t_numericPacked.data()+i*stride,t_update.basisExpected.data()+i*3,6)) return 10;
        }
        std::uint32_t owner = 0, depth = 0;
        if (!ReadCommitLock(geometry,owner,depth) || owner != n.lockOwner || depth != 1) return 11;
        const auto token = CurrentBindingToken();
        auto identity = NumericHash(std::span<const std::uintptr_t>(token.tokens));
        if (before) proof.pre = identity;
        else proof.post = identity;
        return 0;
    }

    const void* SelectControlledCommit(void* geometry, const void* xyz) noexcept
    {
        Timer samplePreCommit{Stage::PreCommit};
        auto& n = t_dispatch.numeric;
        const auto reject = [&](ControlledGate reason) {
            n.controlledGate = reason;
            return xyz;
        };
        if (!g_runtime.status.controlledCommitArmed) { return reject(ControlledGate::Disabled); }
        if (g_runtime.stickyWriteDisabled.load()) { return reject(ControlledGate::StickyDisabled); }
        if (n.substituted) { return reject(ControlledGate::AlreadySubstituted); }
        n.controlled = ControlledResult::Ineligible;
        // First failing gate, in deterministic order; no relaxation.
        if (t_updateDepth != 1 || !t_dispatch.active || !t_dispatch.target || !t_update.target ||
            t_update.targetAmbiguous || t_update.targetCandidates != 1 || t_update.actor != 0x14 ||
            t_update.bindingObserved || (!t_update.captureEpoch && !g_runtime.status.persistentCommitArmed) ||
            t_update.currentShape != geometry || t_update.resolvedMorphData != t_dispatch.morphData) {
            return reject(ControlledGate::Target);
        }
        if (!t_update.declared.complete || t_update.declared.matches != 1 || !t_update.declared.part) {
            return reject(ControlledGate::Declaration);
        }
        if (!t_update.resetEntered || !t_update.commitReturned || !t_update.basisValid) {
            return reject(ControlledGate::Reset);
        }
        if (!t_dispatch.completeResolution || !t_dispatch.prefixMatch || !t_dispatch.actualAuxEligible) {
            return reject(ControlledGate::NativePrefix);
        }
        if (g_runtime.config.selective && t_dispatch.matched) {
            const auto token = CurrentBindingToken();
            proof.pre = NumericHash(std::span<const std::uintptr_t>(token.tokens));
            if (!t_dispatch.planBuilt) proof.failure = VerifyReplacement(geometry, true);
            if (proof.failure) {
                t_dispatch.matched = false;
                return reject(ControlledGate::FinalCheck);
            }
        }
        if (!t_dispatch.planBuilt || !t_dispatch.lockedSample || t_dispatch.decodeBasis != 1) {
            return reject(ControlledGate::Plan);
        }
        if (t_dispatch.evaluatorEntries != 1 || n.commits != 1 || n.prepare != 10 || n.floating != 1 ||
            n.owned.status != OwnedCommitStatus::Prepared) { return reject(ControlledGate::Numeric); }
        if (!n.featureCommit) { return reject(ControlledGate::Route); }
        if (n.owned.changedPacked == 0) { return reject(ControlledGate::NoPackedChange); }
        if (!t_dispatch.topologyMatch) { return reject(ControlledGate::Topology); }
        if (g_runtime.cache) {
            const auto plan = g_runtime.cache->Evaluate(t_dispatch.sourceWeights, t_dispatch.sourcePresent);
            if (!g_runtime.config.strict || !t_dispatch.matched || plan.action != BatchAction::Compose ||
                plan.weights != t_dispatch.batch.weights || plan.present != t_dispatch.batch.present ||
                plan.positive != t_dispatch.batch.positive) return reject(ControlledGate::Weight);
        } else if (t_dispatch.proxy.state != ProxyInputState::Positive || !t_dispatch.scaledExperiment ||
            !std::isfinite(t_dispatch.proxy.weight) || t_dispatch.proxy.weight <= 0.0F ||
            t_dispatch.proxy.weight > t_dispatch.gain ||
            t_dispatch.proxy.weight != ControlledWeight(t_dispatch.rawProxyWeight, t_dispatch.gain)) {
            return reject(ControlledGate::Weight);
        }
        if (reinterpret_cast<std::uintptr_t>(xyz) != n.temporary ||
            !CurrentCommitDomain(geometry) || std::fegetround() != FE_TONEAREST) {
            return reject(ControlledGate::Domain);
        }
        if (runtime::IdentifyEvaluatorBackend(g_runtime.moduleBase) != g_runtime.backend ||
            !VerifyFingerprint()) { return reject(ControlledGate::Backend); }
        if (!t_update.resolverChain.SameIdentity(t_dispatch.entryChain) ||
            !t_dispatch.entryChain.SameIdentity(t_dispatch.lockedChain)) { return reject(ControlledGate::Chain); }
        if (!t_dispatch.entryAnchor.valid || t_dispatch.entryAnchor != t_dispatch.lockedAnchor) {
            return reject(ControlledGate::Anchor);
        }
        std::uint32_t owner = 0, depth = 0;
        if (!ReadCommitLock(geometry, owner, depth) || owner != n.lockOwner ||
            depth != 1 || n.lockDepthBefore != depth) { return reject(ControlledGate::Lock); }
        const auto now = ReadResourceChain(t_update.node, geometry, t_dispatch.morphData);
        if (!t_dispatch.lockedChain.SameIdentity(now)) { return reject(ControlledGate::CurrentChain); }
        if (ReadRecordAnchor(t_dispatch.morphData, t_dispatch.proxyRecord) != t_dispatch.lockedAnchor) {
            return reject(ControlledGate::CurrentAnchor);
        }
        const auto topology = ComputeTopology(geometry, g_runtime.asset);
        if (topology.result.status != TopologyStatus::Exact || topology.result.actualHash != g_runtime.asset.topologyHash ||
            topology.renderer != t_dispatch.topology.renderer || topology.indexBuffer != t_dispatch.topology.indexBuffer ||
            topology.data != t_dispatch.topology.data) { return reject(ControlledGate::CurrentTopology); }
        const auto token = CurrentBindingToken();
        const auto epoch = t_update.lifecycleEpoch;
        const std::unique_lock lock(g_runtime.bindingMutex, std::try_to_lock);
        if (!lock) { return reject(ControlledGate::BindingBusy); }
        if (g_runtime.config.strict && g_runtime.priorReadyEpoch == epoch && g_runtime.priorReadyThread != owner) {
            ++g_runtime.rejects[static_cast<unsigned>(diagnostics::BatchRejectReason::ThreadMismatch)];
            return reject(ControlledGate::PriorBinding);
        }
        if (g_runtime.cache && (g_runtime.priorRecords != t_records ||
            (g_runtime.controlled.State() == ControlledState::Applied && g_runtime.applicationRecords != t_records) ||
            !CheckBatchRecords(false))) return reject(ControlledGate::CurrentAnchor);
        if (!g_runtime.controlled.CanSelect()) {
            n.controlled = ControlledResult::BudgetUsed; return reject(ControlledGate::BudgetUsed);
        }
        if (epoch != g_runtime.lifecycleEpoch.load() || g_runtime.loadBlocked.load() ||
            g_runtime.stickyWriteDisabled.load() || g_runtime.priorReadyEpoch != epoch ||
            g_runtime.priorReadyThread != owner || g_runtime.priorReadyToken != token ||
            (g_runtime.status.continuousCommitArmed && (( !g_runtime.status.persistentCommitArmed && g_runtime.priorReadyCapture != t_update.captureEpoch) ||
                (g_runtime.controlled.State() == ControlledState::Applied &&
                    ((!g_runtime.status.persistentCommitArmed && g_runtime.applicationCapture != t_update.captureEpoch) || g_runtime.applicationEpoch != epoch ||
                     g_runtime.applicationToken != token || g_runtime.applicationThread != owner)))) ||
            !g_runtime.binding.Matches(epoch, token, g_runtime.config.minimumStableUpdates)) {
            n.controlled = ControlledResult::Warmup; return reject(ControlledGate::PriorBinding);
        }
        // Re-read original input at the final admission boundary, after all
        // metadata observations. A changed source must never be replaced.
        auto actual = std::span(t_actualXYZ).first(n.components);
        const auto native = std::span(t_nativeXYZ).first(n.components);
        const auto owned = std::span(t_ownedXYZ).first(n.components);
        if (!ReadBytes(n.temporary, actual.data(), actual.size_bytes()) ||
            std::memcmp(actual.data(), native.data(), actual.size_bytes()) != 0 ||
            NumericHash(owned) != n.ownedFloatHash ||
            !CurrentCommitDomain(geometry) || !ReadCommitLock(geometry, owner, depth) ||
            owner != n.lockOwner || depth != 1) {
            return reject(ControlledGate::FinalCheck);
        }
        if (g_runtime.config.selective) {
            proof.failure = VerifyReplacement(geometry, true);
            if (proof.failure || !g_runtime.binding.Matches(epoch,token,
                g_runtime.config.minimumStableUpdates) || g_runtime.loadBlocked.load() ||
                g_runtime.stickyWriteDisabled.load()) {
                t_dispatch.matched = false;
                return reject(ControlledGate::FinalCheck);
            }
        }
        // Consume budget before forwarding, even if post verification fails.
        if (!g_runtime.controlled.Select(true)) { return reject(ControlledGate::SessionRejected); }
        n.controlledGate = ControlledGate::Admitted;
        if (g_runtime.cache) g_runtime.applicationRecords = t_records;
        g_runtime.applicationToken = token;
        g_runtime.applicationEpoch = epoch;
        g_runtime.applicationThread = owner;
        g_runtime.applicationCapture = t_update.captureEpoch;
        if (g_runtime.status.continuousCommitArmed || g_runtime.config.strict) {
            g_runtime.pendingNode.store(reinterpret_cast<std::uintptr_t>(t_update.node));
        }
        n.controlled = ControlledResult::Selected;
        n.substituted = true;
        g_runtime.mergedExecutions.fetch_add(1);
        return t_ownedXYZ.data();
    }

    void EndNumericCommit(void* geometry, diagnostics::TraceEvent& witness) noexcept
    {
        auto& n = t_dispatch.numeric;
        Timer verification{Stage::Verification};
        witness.site = diagnostics::Site::NumericPacked;
        witness.dispatchGeometry = reinterpret_cast<std::uintptr_t>(geometry);
        witness.morphData = reinterpret_cast<std::uintptr_t>(t_dispatch.morphData);
        witness.node = reinterpret_cast<std::uintptr_t>(t_update.node);
        witness.count = n.components;
        witness.geometry = t_update.basisBase;
        n.packed = witness.flag = n.floating;
        if (n.floating != 1 || n.commits != 1) { return; }
        std::uintptr_t buffer = 0;
        std::uint16_t vertices = 0;
        std::uint64_t desc = 0;
        const auto g = reinterpret_cast<std::uintptr_t>(geometry);
        const auto stride = t_update.basisStride;
        if (!ReadRaw(g + 0x180, buffer) || buffer != t_update.basisBase ||
            !ReadRaw(g + 0x164, vertices) || vertices * 3u != n.components ||
            !ReadRaw(g + 0x150, desc) || ((desc >> 2) & 0x3C) != stride || stride < 6 || stride > 60 ||
            t_update.lifecycleEpoch != g_runtime.lifecycleEpoch.load() || g_runtime.loadBlocked.load()) {
            n.packed = witness.flag = 5; return;
        }
        if (!ReadBytes(buffer, t_numericPacked.data(), static_cast<std::size_t>(vertices) * stride)) {
            n.packed = witness.flag = 4; return;
        }
        std::uint64_t expected = 0xCBF29CE484222325ull, actual = expected, merged = expected;
        const auto hash = [](std::uint64_t h, std::uint16_t value) {
            for (unsigned i = 0; i < 2; ++i) { h = (h ^ static_cast<std::uint8_t>(value >> (8*i))) * 0x100000001B3ull; }
            return h;
        };
        for (std::size_t i = 0; i < n.components; ++i) {
            std::uint16_t observed = 0;
            std::memcpy(&observed, t_numericPacked.data() + (i/3)*stride + (i%3)*2, 2);
            const auto want = PackOgBasis(t_nativeXYZ[i]);
            // Never read stale or partially accumulated merged scratch.
            expected = hash(expected, want);
            actual = hash(actual, observed);
            if (n.proxyStatus == ProxyShadowStatus::Prepared) { merged = hash(merged, PackOgBasis(t_mergedXYZ[i])); }
            witness.shape += observed != want;
            if (n.substituted) { n.appliedMismatch += observed != PackOgBasis(t_ownedXYZ[i]); }
        }
        if (g_runtime.cache) {
            if (g_runtime.config.selective) proof.nativePacked = expected;
            t_dispatch.evidence.expected = n.substituted ? n.ownedPackedHash : expected;
            t_dispatch.evidence.actual = actual;
            t_dispatch.evidence.packedMismatch += n.substituted ? n.appliedMismatch : witness.shape;
        }
        witness.base = expected;
        witness.auxiliary = actual;
        if (n.proxyStatus == ProxyShadowStatus::Prepared) { witness.resourceArgument = merged; }
        n.packed = witness.flag = witness.shape == 0 ? 1 : 9;
        if (g_runtime.cache) {
            std::uint32_t owner = 0;
            t_dispatch.matched = t_dispatch.matched && ReadCommitLock(geometry, owner, n.lockDepthAfter) &&
                owner == n.lockOwner && n.lockDepthAfter == n.lockDepthBefore && CurrentCommitDomain(geometry) && CheckBatchRecords(false);
        }
        if (g_runtime.config.selective && g_runtime.config.strict && t_dispatch.matched) {
            const auto error = proof.pre ? VerifyReplacement(geometry, false) : 0u;
            if (error) proof.failure = 100 + error;
            t_dispatch.matched = !error && (!proof.pre || proof.pre == proof.post);
        }
        if (t_dispatch.fallbackLock) {
            std::uint32_t owner = 0;
            t_dispatch.fallbackLock = ReadCommitLock(geometry, owner, n.lockDepthAfter) &&
                owner == n.lockOwner && n.lockDepthAfter == n.lockDepthBefore && CurrentCommitDomain(geometry);
        }
        if (n.substituted) {
            n.appliedActualHash = actual;
            std::uint32_t ownerAfter = 0;
            const bool exact = (!g_runtime.cache || t_dispatch.matched) && n.controlled == ControlledResult::Selected && n.appliedMismatch == 0 &&
                actual == n.ownedPackedHash && n.ownedPackedHash == merged &&
                ReadCommitLock(geometry, ownerAfter, n.lockDepthAfter) && ownerAfter == n.lockOwner &&
                n.lockDepthAfter == n.lockDepthBefore && CurrentCommitDomain(geometry);
            // 11 is substituted, not native packed equality.
            n.packed = witness.flag = exact ? 11 : 9;
            n.owned.status = exact ? OwnedCommitStatus::Exact : OwnedCommitStatus::ContextChanged;
            n.controlled = exact ? ControlledResult::AppliedExact : ControlledResult::Failed;
            if (!exact) { g_runtime.stickyWriteDisabled.store(true); }
            return;
        }
        if (n.owned.status == OwnedCommitStatus::Prepared) {
            std::uint32_t ownerAfter = 0;
            if (!ReadCommitLock(geometry, ownerAfter, n.lockDepthAfter) || ownerAfter != n.lockOwner ||
                n.lockDepthAfter != n.lockDepthBefore || !CurrentCommitDomain(geometry)) {
                n.owned.status = OwnedCommitStatus::LockMismatch;
            } else if (n.packed != 1) {
                n.owned.status = OwnedCommitStatus::NativeMismatch;
            } else if (n.ownedPackedHash != witness.resourceArgument) {
                n.owned.status = OwnedCommitStatus::PackedMismatch;
            } else {
                n.owned.status = OwnedCommitStatus::Exact;
            }
        }
    }

    void BeginDispatch(
        void* a_morphData,
        std::uint32_t a_count,
        const std::uint32_t* a_indices,
        const float* a_weights,
        void* a_geometry) noexcept
    {
        if (t_updateDepth != 1) { return; }
        if (g_runtime.config.strict && t_dispatch.active) {
            t_update.targetAmbiguous = true;
            if (t_dispatch.numeric.substituted || g_runtime.pendingNode.load())
                g_runtime.stickyWriteDisabled.store(true);
        }
        t_dispatch = {};
        t_update.decodeGeometry = nullptr;
        t_update.decodeEvaluatorEntries = 0;
        t_update.decodeBackendMatch = false;
        if (t_update.basisShape && a_geometry == t_update.basisShape && a_morphData &&
            a_morphData == t_update.resolvedMorphData) {
            t_update.decodeGeometry = a_geometry;
        }
        if (!t_update.target || t_update.targetAmbiguous || !t_update.currentShape ||
            a_geometry != t_update.currentShape ||
            !g_runtime.status.configured || g_runtime.loadBlocked.load() ||
            t_update.lifecycleEpoch != g_runtime.lifecycleEpoch.load()) {
            return;
        }
        t_dispatch.active = true;
        t_dispatch.target = true;
        t_dispatch.morphData = a_morphData;
        t_dispatch.geometry = a_geometry;
        if (g_runtime.config.selective) {
            proof = {};
            t_dispatch.indices = reinterpret_cast<std::uintptr_t>(a_indices);
            t_dispatch.weights = reinterpret_cast<std::uintptr_t>(a_weights);
        }
        t_dispatch.inputCount = a_count;
        Timer mapping{Stage::Mapping};
        if (a_count > kNativeChannelCount || (a_count && (!a_indices || !a_weights))) {
            if (g_runtime.config.strict) ++g_runtime.rejects[static_cast<unsigned>(diagnostics::BatchRejectReason::InvalidInput)];
            t_dispatch = {};
            return;
        }
        for (std::uint32_t input = 0; input < a_count; ++input) {
            const auto channel = a_indices ? a_indices[input] : kNativeChannelCount;
            if (channel >= kNativeChannelCount || t_dispatch.sourcePresent[channel] ||
                !std::isfinite(a_weights[input]) || a_weights[input] < 0.0F || a_weights[input] > 1.0F) {
                if (g_runtime.config.strict) ++g_runtime.rejects[static_cast<unsigned>(diagnostics::BatchRejectReason::InvalidInput)];
                t_dispatch = {};
                return;
            }
            {
                t_dispatch.sourceWeights[channel] = a_weights[input];
                t_dispatch.sourcePresent[channel] = true;
            }
        }
        if (g_runtime.cache) {
            t_dispatch.batch = g_runtime.cache->Evaluate(t_dispatch.sourceWeights, t_dispatch.sourcePresent);
        } else {
            t_dispatch.proxy = EvaluateSingleSource(g_runtime.graph, g_runtime.sourceChannel,
                t_dispatch.sourceWeights, t_dispatch.sourcePresent);
        }
        t_dispatch.rawProxyWeight = t_dispatch.proxy.weight;
        t_dispatch.scaledExperiment = g_runtime.status.controlledCommitArmed;
        t_dispatch.gain = !t_dispatch.scaledExperiment ? 1.0F : g_runtime.status.persistentCommitArmed ?
            static_cast<float>(g_runtime.config.persistentGainPercent) / 100.0F : kControlledGain;
        if (t_dispatch.scaledExperiment && t_dispatch.proxy.state == ProxyInputState::Positive) {
            t_dispatch.proxy.weight = ControlledWeight(t_dispatch.rawProxyWeight, t_dispatch.gain);
            // Underflow must not manufacture positive weight or a candidate.
            if (t_dispatch.proxy.weight == 0.0F) { t_dispatch.proxy.state = ProxyInputState::ExplicitZero; }
        }
        mapping.Stop();
        Timer validation{Stage::Validation};
        t_dispatch.completeResolution = ResolveInputs(a_morphData, a_count, a_indices, a_weights, t_dispatch.resolved);
        if (!t_dispatch.completeResolution || a_morphData != t_update.resolvedMorphData ||
            !g_runtime.status.assetValid) {
            return;
        }
        std::uintptr_t table = 0;
        std::uint32_t primaryCount = 0;
        if (!ValidateProxyBinding(a_geometry, a_morphData, table, primaryCount, t_dispatch.proxyRecord)) {
            t_dispatch.proxyRecord = 0;
            return;
        }
        t_dispatch.topology = ComputeTopology(a_geometry, g_runtime.asset);
        t_dispatch.topologyMatch = t_dispatch.topology.result.status == TopologyStatus::Exact &&
            t_dispatch.topology.result.actualHash == g_runtime.asset.topologyHash;
        if (VerifyFingerprint()) {
            t_dispatch.entryChain = ReadResourceChain(t_update.node, a_geometry, a_morphData);
        }
        t_dispatch.entryAnchor = ReadRecordAnchor(a_morphData, t_dispatch.proxyRecord);
        if (!CheckBatchRecords(true)) t_dispatch.entryAnchor.valid = false;

    }

    bool TryEvaluator(
        std::uint32_t a_count,
        const void* a_records,
        const void* a_auxiliary,
        const float* a_weights,
        void* a_geometry,
        EvaluatorFn) noexcept
    {
        if (t_updateDepth == 1 && t_update.decodeGeometry && a_geometry == t_update.decodeGeometry) {
            ++t_update.decodeEvaluatorEntries;
            t_update.decodeBackendMatch =
                runtime::IdentifyEvaluatorBackend(g_runtime.moduleBase) == g_runtime.backend &&
                g_runtime.backend != runtime::EvaluatorBackend::UnknownModified;
        }
        if (t_updateDepth != 1 || !t_dispatch.active || !t_dispatch.target || a_geometry != t_dispatch.geometry) {
            return false;
        }
        ++t_dispatch.evaluatorEntries;
        t_dispatch.actualCount = a_count;
        if (t_dispatch.evaluatorCalled) {
            if (t_dispatch.numeric.substituted) {
                g_runtime.stickyWriteDisabled.store(true);
                t_dispatch.numeric.controlled = ControlledResult::Failed;
            }
            if (t_dispatch.injected) {
                REX::CRITICAL("[FERF] retarget executor observed a second evaluator entry after injection");
                TerminateProcess(GetCurrentProcess(), ERROR_INVALID_STATE);
            }
            return false;
        }
        t_dispatch.evaluatorCalled = true;
        if (runtime::IdentifyEvaluatorBackend(g_runtime.moduleBase) != g_runtime.backend) { return false; }
        if (!t_update.resetEntered || !t_update.commitReturned || !t_update.basisValid ||
            g_runtime.stickyWriteDisabled.load() || !t_dispatch.proxyRecord ||
            !t_dispatch.resolved.recordsSupported || !t_dispatch.resolved.auxiliarySupported ||
            a_count != t_dispatch.resolved.count ||
            a_count > kNativeChannelCount || !a_records || !a_weights) {
            return false;
        }

        std::array<std::uintptr_t, kNativeChannelCount> records{};
        std::array<float, kNativeChannelCount> weights{};
        std::array<std::uintptr_t, kNativeChannelCount> auxiliary{};
        if (!ReadBytes(reinterpret_cast<std::uintptr_t>(a_records), records.data(), a_count * sizeof(std::uintptr_t)) ||
            !ReadBytes(reinterpret_cast<std::uintptr_t>(a_weights), weights.data(), a_count * sizeof(float))) {
            return false;
        }
        for (std::uint32_t index = 0; index < a_count; ++index) {
            if (records[index] != t_dispatch.resolved.records[index] ||
                weights[index] != t_dispatch.resolved.weights[index] ||
                records[index] == t_dispatch.proxyRecord) {
                    return false;
            }
        }
        t_dispatch.evalRecords = reinterpret_cast<std::uintptr_t>(a_records);
        t_dispatch.evalWeights = reinterpret_cast<std::uintptr_t>(a_weights);
        t_dispatch.evalAux = reinterpret_cast<std::uintptr_t>(a_auxiliary);
        t_dispatch.prefixMatch = true;
        if (a_auxiliary) {
            if (!ReadBytes(reinterpret_cast<std::uintptr_t>(a_auxiliary), auxiliary.data(),
                    a_count * sizeof(std::uintptr_t))) {
                    return false;
            }
            for (std::uint32_t index = 0; index < a_count; ++index) {
                if (auxiliary[index] != 0) {
                            return false;
                }
            }
        }

        t_dispatch.actualAuxEligible = true;
        if (g_runtime.cache) {
            t_dispatch.planBuilt = g_runtime.config.strict && t_dispatch.batch.action == BatchAction::Compose;
            return false;
        }
        // Native prefix is now independently eligible. A proxy plan is positive-only.
        if (t_dispatch.proxy.state != ProxyInputState::Positive) { return false; }
        RetargetPlan plan;
        if (BuildAdditivePlan(
                std::span(records).first(a_count),
                std::span(weights).first(a_count),
                t_dispatch.proxyRecord,
                t_dispatch.proxy.weight,
                plan) != RetargetPlanError::None) {
            return false;
        }
        if (!plan.proxyIncluded) {
            return false;
        }
        t_dispatch.planBuilt = true;
        g_runtime.builtShadowPlans.fetch_add(1);
        g_runtime.lastRecordCount.store(plan.count);
        g_runtime.lastProxyWeightBits.store(
            static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(t_dispatch.proxy.weight)));
        return false;
    }

    struct DispatchTrace
    {
        diagnostics::TraceEvent& witness;
        diagnostics::TraceEvent& topology;
        diagnostics::TraceEvent& comparison;
        std::array<diagnostics::TraceEvent, 11>& lifetime;
    };

    static bool FinishDispatch(DispatchTrace* trace) noexcept
    {
        if (t_updateDepth != 1) { return false; }
        // The decode context belongs only to the just-completed BatchDispatch.
        t_update.decodeGeometry = nullptr;
        t_update.decodeEvaluatorEntries = 0;
        t_update.decodeBackendMatch = false;
        if (!t_dispatch.active) { return false; }
        const auto backend = runtime::IdentifyEvaluatorBackend(g_runtime.moduleBase);
        const bool backendMatch = backend == g_runtime.backend &&
            backend != runtime::EvaluatorBackend::UnknownModified;
        const bool zero = t_dispatch.evaluatorEntries == 0 && t_dispatch.completeResolution &&
            t_dispatch.resolved.tableValid && t_dispatch.resolved.count == 0 &&
            t_dispatch.resolved.recordsSupported && t_dispatch.resolved.auxiliarySupported;
        if (zero && t_dispatch.proxyRecord && t_dispatch.proxy.state == ProxyInputState::Positive) {
            RetargetPlan plan;
            if (BuildAdditivePlan({}, {}, t_dispatch.proxyRecord, t_dispatch.proxy.weight, plan) == RetargetPlanError::None && plan.proxyIncluded) {
                t_dispatch.planBuilt = true;
                g_runtime.builtShadowPlans.fetch_add(1);
                g_runtime.lastRecordCount.store(plan.count);
                g_runtime.lastProxyWeightBits.store(std::bit_cast<std::uint32_t>(t_dispatch.proxy.weight));
            }
        }
        const auto epoch = t_update.lifecycleEpoch;
        if (!g_runtime.loadBlocked.load() && epoch == g_runtime.lifecycleEpoch.load() &&
            VerifyFingerprint()) {
            t_dispatch.exitChain = ReadResourceChain(t_update.node, t_dispatch.geometry, t_dispatch.morphData);
            t_dispatch.exitAnchor = ReadRecordAnchor(t_dispatch.morphData, t_dispatch.proxyRecord);
        }
        const bool chainConsistent = t_dispatch.lockedSample &&
            t_update.resolverChain.SameIdentity(t_dispatch.entryChain) &&
            t_dispatch.entryChain.SameIdentity(t_dispatch.lockedChain) &&
            t_dispatch.lockedChain.SameIdentity(t_dispatch.exitChain);
        const bool anchorConsistent = t_dispatch.entryAnchor.valid &&
            t_dispatch.entryAnchor == t_dispatch.lockedAnchor &&
            t_dispatch.lockedAnchor == t_dispatch.exitAnchor && CheckBatchRecords(false);
        bool epochCurrent = false;
        std::uint64_t serial = 0;
        unsigned stable = 0;
        {
            const std::unique_lock lock(g_runtime.bindingMutex, std::try_to_lock);
            if (lock) {
                epochCurrent = epoch == g_runtime.lifecycleEpoch.load() && !g_runtime.loadBlocked.load();
                const auto token = CurrentBindingToken();
                const bool first = !t_update.bindingObserved;
                t_update.bindingObserved = true;
                if (g_runtime.cache && anchorConsistent && epochCurrent && g_runtime.priorRecords != t_records) {
                    g_runtime.priorReadyEpoch = 0;
                    g_runtime.binding.Invalidate();
                    g_runtime.priorRecords = t_records;
                }
                t_dispatch.bindingStable = g_runtime.binding.Observe(epoch, token,
                    first && epochCurrent && chainConsistent && anchorConsistent && t_dispatch.topologyMatch,
                    g_runtime.config.minimumStableUpdates);
                serial = g_runtime.binding.Serial();
                stable = g_runtime.binding.Stable();
            }
        }
        // A zero-native hypothetical plan has no locked decode witness and is
        // not a lifecycle-consistent candidate in R5.
        auto& n = t_dispatch.numeric;
        // A missing/early-return post-commit observation cannot leave a
        // prepared result looking like a completed comparison.
        if (n.owned.status == OwnedCommitStatus::Prepared) { n.owned.status = OwnedCommitStatus::ContextChanged; }
        const bool numericExact = n.prepare == 10 && n.commits == 1 && t_dispatch.evaluatorEntries == 1 &&
            n.floating == 1 && n.packed == 1;
        if (g_runtime.cache && !n.substituted) {
            if (!numericExact || t_update.targetAmbiguous || t_update.targetCandidates != 1 || !t_dispatch.matched || !epochCurrent || !backendMatch || !chainConsistent ||
                !anchorConsistent || !t_dispatch.bindingStable || !t_dispatch.topologyMatch ||
                epoch != g_runtime.lifecycleEpoch.load() || g_runtime.loadBlocked.load()) ++g_runtime.batchRejected;
            else if (t_dispatch.batch.action == BatchAction::NativeFallback) ++g_runtime.batchFallback;
            else ++g_runtime.batchExact;
        }
        if (g_runtime.config.selective && !g_runtime.config.strict && t_update.captureEpoch && g_runtime.cache) {
            const std::unique_lock guard(g_runtime.bindingMutex, std::try_to_lock);
            if (guard) {
                const auto& p = g_runtime.config.policies;
                const auto& sel = t_dispatch.selection;
                auto b = t_dispatch.evidence;
                b.sequence = ++g_runtime.sequence;
                b.present = t_dispatch.batch.present;
                b.positive = t_dispatch.batch.positive;
                for (unsigned i=0; i<b.inputs.size(); ++i) b.inputs[i] = std::bit_cast<unsigned>(t_dispatch.sourceWeights[i]);
                for (unsigned i=0; i<g_runtime.cache->Size(); ++i) {
                    b.weights[i] = std::bit_cast<unsigned>(t_dispatch.batch.weights[i]);
                    if (b.weights[i]) b.active |= 1ULL << i;
                }
                using R = diagnostics::BatchRejectReason;
                if (!t_dispatch.completeResolution || !t_dispatch.prefixMatch || !t_dispatch.actualAuxEligible)
                    b.reason = R::InvalidInput;
                else if (!t_dispatch.resolved.count) b.reason = R::ZeroNative;
                else if (!t_dispatch.lockChecked) b.reason = R::LockMismatch;
                else if (!t_dispatch.recordsChecked) b.reason = R::RecordMismatch;
                else if (!numericExact || !t_dispatch.matched || !sel.count) b.reason = R::NumericalMismatch;
                else if (!chainConsistent || !anchorConsistent || !t_dispatch.bindingStable || !backendMatch ||
                    !epochCurrent || t_update.targetAmbiguous || t_update.targetCandidates != 1 ||
                    g_runtime.loadBlocked.load() || epoch != g_runtime.lifecycleEpoch.load()) b.reason = R::InvalidResource;
                g_runtime.replacement = {p.replace, p.additive, sel.preserved, sel.replaced,
                    t_dispatch.filteredHash, t_dispatch.candidatePacked, sel.count, sel.retained, b, static_cast<unsigned>(g_runtime.cache->Size())};
            }
        }
        const bool proxyPrepared = n.proxyStatus == ProxyShadowStatus::Prepared;
        if (n.prepare != 0) { g_runtime.numericAttempts.fetch_add(1); }
        if (numericExact) { g_runtime.numericPassed.fetch_add(1); }
        if (proxyPrepared) { g_runtime.proxyShadowPrepared.fetch_add(1); }
        if (n.proxyStatus == ProxyShadowStatus::Failed) { g_runtime.proxyShadowFailed.fetch_add(1); }
        const bool candidate = numericExact && proxyPrepared && epochCurrent && epoch == g_runtime.lifecycleEpoch.load() && !g_runtime.loadBlocked.load() &&
            chainConsistent && anchorConsistent &&
            t_dispatch.planBuilt && (zero || (t_dispatch.evaluatorEntries == 1 &&
            t_dispatch.prefixMatch && t_dispatch.actualAuxEligible && t_dispatch.decodeBasis == 1)) && backendMatch &&
            t_dispatch.proxyRecord && t_dispatch.topologyMatch && t_dispatch.bindingStable &&
            t_update.resetEntered && t_update.commitReturned && t_update.basisValid &&
            (g_runtime.cache ? t_dispatch.matched && n.featureCommit : t_dispatch.proxy.state == ProxyInputState::Positive) && !g_runtime.stickyWriteDisabled.load();
        if (n.owned.status != OwnedCommitStatus::NotAttempted) { g_runtime.ownedCommitAttempts.fetch_add(1); }
        const bool ownedReady = candidate && n.owned.status == OwnedCommitStatus::Exact;
        if (ownedReady) { g_runtime.ownedCommitReady.fetch_add(1); }
        if (candidate) { g_runtime.candidateShadowPlans.fetch_add(1); }
        else if (!n.substituted && t_dispatch.proxy.state == ProxyInputState::Positive) { g_runtime.rejectedPlans.fetch_add(1); }
        if (g_runtime.status.controlledCommitArmed) {
            const std::unique_lock lock(g_runtime.bindingMutex, std::try_to_lock);
            if (lock) {
                const auto token = CurrentBindingToken();
                t_update.controlledProcessed = true;
                const bool same = (!g_runtime.cache || (g_runtime.applicationRecords == t_records && t_dispatch.matched &&
                    n.featureCommit && g_runtime.binding.Serial() == serial)) && epoch == g_runtime.lifecycleEpoch.load() &&
                    (!g_runtime.status.continuousCommitArmed || g_runtime.status.persistentCommitArmed || g_runtime.applicationCapture == t_update.captureEpoch) &&
                    SameApplicationDomain(g_runtime.applicationToken, token, g_runtime.applicationEpoch, epoch,
                        g_runtime.applicationThread, GetCurrentThreadId(), g_runtime.loadBlocked.load());
                const bool common = epochCurrent && chainConsistent && anchorConsistent && backendMatch &&
                    t_dispatch.bindingStable && t_dispatch.topologyMatch && t_update.resetEntered &&
                    t_update.commitReturned && t_update.basisValid && t_dispatch.decodeBasis == 1 &&
                    t_dispatch.evaluatorEntries == 1 && n.commits == 1;
                const bool wasRecovered = g_runtime.controlled.State() == ControlledState::Recovered;
                bool appliedVerified = false;
                if (n.substituted) {
                    const bool passed = same && common && !t_update.targetAmbiguous && t_update.targetCandidates == 1 && n.controlled == ControlledResult::AppliedExact &&
                        !g_runtime.stickyWriteDisabled.load();
                    if (g_runtime.controlled.Finish(passed)) {
                        g_runtime.controlledPassed.fetch_add(1);
                        if (g_runtime.status.persistentCommitArmed && !t_update.captureEpoch) {
                            g_runtime.outsideCaptureApplied.fetch_add(1);
                        }
                        appliedVerified = true;
                    }
                    else {
                        n.controlled = ControlledResult::Failed;
                        g_runtime.controlledFailed.fetch_add(1);
                        g_runtime.stickyWriteDisabled.store(true);
                    }
                } else if (g_runtime.controlled.State() == ControlledState::Applied) {
                    const bool recovered = (!g_runtime.cache || t_dispatch.batch.action == BatchAction::NativeFallback ||
                        n.owned.status == OwnedCommitStatus::Exact) && same && common && numericExact && !g_runtime.stickyWriteDisabled.load() &&
                        (t_dispatch.fallbackLock || n.owned.status == OwnedCommitStatus::Exact) &&
                        !t_update.targetAmbiguous && t_update.targetCandidates == 1;
                    if (g_runtime.controlled.Recover(recovered)) {
                        n.controlled = ControlledResult::RecoveryExact;
                        g_runtime.recoveryPassed.fetch_add(1);
                    } else {
                        n.controlled = ControlledResult::RecoveryFailed;
                        g_runtime.recoveryFailed.fetch_add(1);
                        g_runtime.stickyWriteDisabled.store(true);
                    }
                }
                // A clean native fallback is recoverable. Only a new positive
                // fully verified shadow candidate may rearm a recovered pilot.
                if (g_runtime.status.persistentCommitArmed && wasRecovered && same && ownedReady && !n.substituted &&
                    !g_runtime.stickyWriteDisabled.load()) { g_runtime.controlled.Rearm(true); }
                if (((ownedReady && !n.substituted) || (g_runtime.status.continuousCommitArmed && appliedVerified)) &&
                    !g_runtime.stickyWriteDisabled.load()) {
                    g_runtime.priorReadyEpoch = epoch;
                    g_runtime.priorReadyToken = token;
                    g_runtime.priorReadyThread = GetCurrentThreadId();
                    g_runtime.priorReadyCapture = t_update.captureEpoch;
                } else { g_runtime.priorReadyEpoch = 0; g_runtime.priorReadyCapture = 0; }
                if (g_runtime.controlled.State() != ControlledState::Applied) { g_runtime.pendingNode.store(0); }
                n.sessionSampled = true;
                n.sessionBudget = g_runtime.controlled.Budget();
                n.sessionSelected = g_runtime.controlled.Selected();
                n.sessionState = g_runtime.controlled.State();
                n.sessionPassed = g_runtime.controlledPassed.load();
                n.sessionSerial = g_runtime.binding.Serial();
            } else if (n.substituted) {
                g_runtime.pendingNode.store(0);
                n.controlled = ControlledResult::Failed;
                g_runtime.controlledFailed.fetch_add(1);
                g_runtime.stickyWriteDisabled.store(true);
            }
        }
        if (g_runtime.config.strict) {
            Timer timer{Stage::Witness};
            using R = diagnostics::BatchRejectReason;
            auto& b = t_dispatch.evidence;
            const auto& plan = t_dispatch.batch;
            b.present = plan.present;
            b.positive = plan.positive;
            b.epoch = epoch;
            b.serial = serial;
            const auto token = CurrentBindingToken();
            b.resource = NumericHash(std::span<const std::uintptr_t>(token.tokens));
            b.route = !n.commits ? 0 : n.featureCommit ? 2 : 1;
            for (unsigned i = 0; i < b.inputs.size(); ++i)
                b.inputs[i] = std::bit_cast<unsigned>(t_dispatch.sourceWeights[i]);
            for (unsigned i = 0; i < 2; ++i) {
                b.weights[i] = std::bit_cast<unsigned>(plan.weights[i]);
                if (plan.weights[i] > 0) b.active |= UINT64_C(1) << i;
            }
            const std::unique_lock lock(g_runtime.bindingMutex, std::try_to_lock);
            const auto reason = [&] {
                if (proof.failure && g_runtime.config.selective) return R::RecordMismatch;
                if (n.substituted && n.controlled != ControlledResult::AppliedExact) return R::CommitMismatch;
                if (g_runtime.stickyWriteDisabled.load()) return R::StickyFailure;
                if (!lock) return R::ThreadMismatch;
                if (!epochCurrent || epoch != g_runtime.lifecycleEpoch.load() || g_runtime.loadBlocked.load()) return R::LifecycleChange;
                if (zero) return R::ZeroNative;
                if (!t_dispatch.evaluatorEntries) return R::MissingEvaluator;
                if (!t_dispatch.completeResolution || !t_dispatch.prefixMatch || !t_dispatch.actualAuxEligible) return R::InvalidInput;
                if (!t_dispatch.proxyRecord || !anchorConsistent) return R::RecordMismatch;
                if (!chainConsistent || !backendMatch || t_update.targetAmbiguous) return R::InvalidResource;
                if (!t_dispatch.topologyMatch) return R::TopologyMismatch;
                if (!n.featureCommit) return R::UnsupportedRoute;
                if (n.floating != 1 || b.floatMismatch) return R::NumericalMismatch;
                if (!t_dispatch.lockChecked) return R::LockMismatch;
                if (!t_dispatch.recordsChecked || n.controlledGate == ControlledGate::CurrentAnchor) return R::RecordMismatch;
                if (!t_dispatch.matched || b.packedMismatch || (!n.substituted && !numericExact)) return R::CommitMismatch;
                if (!t_dispatch.bindingStable || !n.sessionSampled) return R::Warmup;
                if (g_runtime.config.selective && !n.substituted && n.controlled != ControlledResult::RecoveryExact &&
                    (n.controlledGate == ControlledGate::Target || n.controlledGate == ControlledGate::BudgetUsed))
                    return R::Warmup;
                if (n.substituted || !b.active || n.controlled == ControlledResult::RecoveryExact) return R::None;
                if (n.controlledGate == ControlledGate::NoPackedChange) return R::NoPackedChange;
                if (n.controlledGate == ControlledGate::Lock) return R::LockMismatch;
                if (n.controlledGate == ControlledGate::CurrentTopology) return R::TopologyMismatch;
                if (n.controlledGate == ControlledGate::PriorBinding || n.controlledGate == ControlledGate::BudgetUsed)
                    return R::Warmup;
                return R::InvalidResource;
            }();
            if (reason != R::None) ++g_runtime.rejects[static_cast<unsigned>(reason)];
            if (lock && epoch == g_runtime.lifecycleEpoch.load()) {
                b.reason = reason;
                b.status = reason != R::None ? 0 : n.substituted ? 1 :
                    n.controlled == ControlledResult::RecoveryExact ? 3 : 2;
                b.sequence = ++g_runtime.sequence;
                if (g_runtime.config.selective) {
                    proof.batch = b;
                    proof.count = t_dispatch.selection.count;
                    proof.preserved = t_dispatch.selection.preserved;
                    proof.replaced = t_dispatch.selection.replaced;
                    proof.contributing = plan.contributing;
                    proof.replace = g_runtime.config.policies.replace;
                    proof.additive = g_runtime.config.policies.additive;
                    proof.fingerprint = g_runtime.config.fingerprint;
                    proof.targets = 2;
                    proof.filtered = t_dispatch.filteredHash;
                    proof.candidatePacked = t_dispatch.candidatePacked;
                    proof.thread = n.lockOwner;
                    proof.depth = n.lockDepthBefore;
                    proof.gate = static_cast<unsigned>(n.controlledGate);
                    g_runtime.events[b.status] = proof;
                    g_runtime.events[4 + b.sequence % 4] = proof;
                } else g_runtime.history[b.status] = b;
            }
        }
        if (!trace) { t_dispatch = {}; return false; }
        auto& [witness, topology, comparison, lifetime] = *trace;
        const auto& e = t_dispatch.topology;
        topology.site = diagnostics::Site::TopologyBuffer;
        topology.shape = e.renderer;
        topology.geometry = e.indexBuffer;
        topology.base = e.data;
        topology.resourceArgument = (static_cast<std::uint64_t>(e.dataSize) << 32) | e.maxDataSize;
        topology.auxiliary = (static_cast<std::uint64_t>(e.offset) << 32) | e.cpuFlags;
        topology.node = e.vertices;
        topology.count = e.triangles;
        topology.flag = static_cast<std::uint8_t>(e.result.status);
        topology.morphData = reinterpret_cast<std::uintptr_t>(t_dispatch.morphData);
        topology.dispatchGeometry = reinterpret_cast<std::uintptr_t>(t_dispatch.geometry);
        comparison.site = diagnostics::Site::TopologyCompare;
        comparison.shape = e.result.expectedIndex;
        comparison.geometry = e.result.actualIndex;
        comparison.base = g_runtime.asset.topologyHash;
        comparison.auxiliary = e.result.actualHash;
        comparison.node = e.result.firstMismatch;
        comparison.resourceArgument = e.width;
        comparison.count = g_runtime.asset.triangleCount;
        comparison.flag = topology.flag;
        comparison.morphData = topology.morphData;
        comparison.dispatchGeometry = topology.dispatchGeometry;
        auto& declaration = lifetime[0];
        declaration.site = diagnostics::Site::DeclaredHeadPart;
        declaration.shape = t_update.declared.npc;
        declaration.geometry = t_update.declared.part;
        declaration.base = t_update.declared.npcId;
        declaration.resourceArgument = t_update.declared.partId;
        declaration.auxiliary = t_update.declared.slotMask;
        declaration.count = t_update.declared.matches;
        declaration.flag = t_update.declared.complete ? 1 : 0;
        const std::array<const ResourceChain*,4> phases{&t_update.resolverChain, &t_dispatch.entryChain,
            &t_dispatch.lockedChain, &t_dispatch.exitChain};
        for (unsigned i = 0; i < phases.size(); ++i) {
            auto& event = lifetime[i+1];
            const auto& chain = *phases[i];
            event.site = diagnostics::Site::ResourceChain;
            event.shape = chain.extra;
            event.geometry = chain.holder;
            event.base = chain.link;
            event.resourceArgument = chain.middle;
            event.auxiliary = chain.owner;
            event.node = chain.nodeResource;
            event.count = chain.refs;
            event.flag = static_cast<std::uint8_t>(((i+1) << 4) | chain.status);
            event.morphData = chain.morphData;
            event.dispatchGeometry = reinterpret_cast<std::uintptr_t>(t_dispatch.geometry);
        }
        auto& binding = lifetime[5];
        binding.site = diagnostics::Site::LifetimeBinding;
        binding.shape = t_dispatch.entryAnchor.table;
        binding.geometry = t_dispatch.proxyRecord;
        binding.base = epoch;
        binding.resourceArgument = serial;
        binding.auxiliary = t_dispatch.entryAnchor.payload;
        binding.node = reinterpret_cast<std::uintptr_t>(t_update.node);
        binding.count = stable;
        binding.flag = (chainConsistent ? 1 : 0) | (epochCurrent ? 2 : 0) |
            (anchorConsistent ? 4 : 0) | (t_dispatch.bindingStable ? 8 : 0) |
            (t_update.declared.complete && t_update.declared.matches == 1 ? 16 : 0) |
            (t_dispatch.lockedSample ? 32 : 0) | (g_runtime.resourceLayoutVerified ? 64 : 0) |
            (candidate ? 128 : 0);
        declaration.dispatchGeometry = binding.dispatchGeometry = reinterpret_cast<std::uintptr_t>(t_dispatch.geometry);
        declaration.morphData = binding.morphData = reinterpret_cast<std::uintptr_t>(t_dispatch.morphData);
        auto& numeric = lifetime[6];
        numeric.site = diagnostics::Site::NumericSummary;
        numeric.shape = static_cast<std::uintptr_t>(t_dispatch.proxy.state);
        numeric.geometry = t_dispatch.proxyRecord;
        numeric.morphData = binding.morphData;
        numeric.base = n.prepare;
        numeric.resourceArgument = (static_cast<std::uint64_t>(n.floating) << 8) | n.packed;
        numeric.auxiliary = (static_cast<std::uint64_t>(n.commits) << 32) | n.proxyError;
        numeric.node = binding.node;
        numeric.dispatchGeometry = binding.dispatchGeometry;
        numeric.count = n.components;
        numeric.flag = static_cast<std::uint8_t>(n.proxyStatus) | (numericExact ? 0x80 : 0);
        auto& owned = lifetime[7];
        owned.site = diagnostics::Site::OwnedCommit;
        owned.shape = n.lockOwner;
        owned.geometry = n.temporary;
        owned.morphData = binding.morphData;
        owned.base = n.ownedFloatHash;
        owned.resourceArgument = n.ownedPackedHash;
        owned.auxiliary = (static_cast<std::uint64_t>(n.owned.changedPacked) << 32) | n.owned.changedFloat;
        owned.node = (static_cast<std::uint64_t>(n.lockDepthBefore) << 32) | n.lockDepthAfter;
        owned.dispatchGeometry = binding.dispatchGeometry;
        owned.count = n.components;
        owned.flag = static_cast<std::uint8_t>(n.owned.status) | (n.featureCommit ? 0x40 : 0) | (ownedReady ? 0x80 : 0);
        auto& control = lifetime[8];
        control.site = diagnostics::Site::ControlledCommit;
        control.shape = n.appliedMismatch;
        control.geometry = n.temporary;
        control.morphData = binding.morphData;
        control.base = n.substituted ? n.ownedPackedHash : 0;
        control.resourceArgument = n.appliedActualHash;
        control.auxiliary = std::bit_cast<std::uint32_t>(t_dispatch.proxy.weight);
        control.node = binding.node;
        control.dispatchGeometry = binding.dispatchGeometry;
        control.count = n.components;
        control.flag = static_cast<std::uint8_t>(n.controlled) | (n.substituted ? 0x80 : 0);
        auto& admission = lifetime[9];
        admission.site = diagnostics::Site::ControlledAdmission;
        admission.shape = static_cast<std::uintptr_t>(n.controlledGate);
        admission.geometry = n.temporary;
        admission.morphData = binding.morphData;
        admission.base = std::bit_cast<std::uint32_t>(t_dispatch.rawProxyWeight);
        admission.resourceArgument = std::bit_cast<std::uint32_t>(t_dispatch.proxy.weight);
        admission.auxiliary = std::bit_cast<std::uint32_t>(t_dispatch.gain);
        admission.node = binding.node;
        admission.dispatchGeometry = binding.dispatchGeometry;
        admission.count = n.components;
        admission.flag = g_runtime.status.persistentCommitArmed ? 2 : t_dispatch.scaledExperiment ? 1 : 0;
        auto& session = lifetime[10];
        session.site = diagnostics::Site::ContinuousSession;
        session.shape = n.sessionSelected;
        session.geometry = n.temporary;
        session.morphData = binding.morphData;
        session.base = epoch;
        session.resourceArgument = n.sessionSerial;
        session.auxiliary = n.sessionPassed;
        session.node = binding.node;
        session.dispatchGeometry = binding.dispatchGeometry;
        session.count = n.sessionBudget;
        session.flag = static_cast<std::uint8_t>(n.sessionState) |
            (n.sessionSampled ? 0x40 : 0) | (g_runtime.status.continuousCommitArmed ? 0x80 : 0) |
            (g_runtime.status.persistentCommitArmed ? 0x20 : 0);
        witness.site = diagnostics::Site::RetargetPlan;
        witness.shape = reinterpret_cast<std::uintptr_t>(t_update.currentShape);
        witness.node = reinterpret_cast<std::uintptr_t>(t_update.node);
        witness.geometry = t_dispatch.proxyRecord;
        witness.morphData = reinterpret_cast<std::uintptr_t>(t_dispatch.morphData);
        witness.dispatchGeometry = reinterpret_cast<std::uintptr_t>(t_dispatch.geometry);
        witness.base = (static_cast<std::uint64_t>(t_update.actor) << 32) | t_update.race;
        witness.auxiliary = (static_cast<std::uint64_t>(t_dispatch.proxy.state) << 32) |
            std::bit_cast<std::uint32_t>(t_dispatch.proxy.weight);
        witness.count = t_dispatch.actualCount;
        witness.resourceArgument = (static_cast<std::uint64_t>(t_dispatch.decodeBasis) << 32) |
            t_dispatch.evaluatorEntries;
        witness.flag = (t_dispatch.topologyMatch ? 1 : 0) |
            (t_dispatch.bindingStable ? 2 : 0) | (t_dispatch.prefixMatch ? 4 : 0) |
            (t_dispatch.actualAuxEligible ? 8 : 0) | (zero ? 16 : 0) |
            (candidate ? 32 : 0) | (backendMatch ? 64 : 0) |
            (t_update.commitReturned ? 128 : 0);
        t_dispatch = {};
        return true;
    }

    void EndUntracedDispatch() noexcept { FinishDispatch(nullptr); }

    bool EndDispatch(diagnostics::TraceEvent& witness, diagnostics::TraceEvent& topology,
                     diagnostics::TraceEvent& comparison, std::array<diagnostics::TraceEvent, 11>& lifetime) noexcept
    {
        DispatchTrace trace{witness, topology, comparison, lifetime};
        return FinishDispatch(&trace);
    }

    const Status& GetStatus() noexcept
    {
        return g_runtime.status;
    }

    bool WriteActive() noexcept
    {
        return false;
    }

    void InvalidateBinding(bool loadBlocked) noexcept
    {
        const std::lock_guard lock(g_runtime.bindingMutex);
        g_runtime.events = {};
        g_runtime.replacement = {};
        g_runtime.history = {};
        g_runtime.loadBlocked.store(loadBlocked);
        g_runtime.lifecycleEpoch.fetch_add(1);
        g_runtime.binding.Invalidate();
        g_runtime.priorReadyEpoch = 0;
        g_runtime.controlled.Interrupt();
        if (g_runtime.controlled.State() == ControlledState::Interrupted) g_runtime.stickyWriteDisabled.store(true);
        g_runtime.priorReadyCapture = 0;
        g_runtime.pendingNode.store(0);
    }

    diagnostics::RetargetManifestSnapshot ManifestSnapshot()
    {
        const std::lock_guard lock(g_runtime.bindingMutex);
        std::array<diagnostics::Timing, diagnostics::stageNames.size()> snapshot{};
        for (std::size_t i = 0; i < counters.size(); ++i) {
            snapshot[i] = counters[i].Snapshot();
        }
        std::array<std::uint64_t, diagnostics::reasons.size()> totals{};
        for (unsigned i = 0; i < totals.size(); ++i) totals[i] = g_runtime.rejects[i].load();
        return {
            .events = g_runtime.events,
            .replacement = g_runtime.replacement,
            .history = g_runtime.history,
            .rejects = totals,
            .mode = g_runtime.config.valid ? g_runtime.config.measurement.c_str() : "Invalid",
            .timing = snapshot,
            .batchExact = g_runtime.batchExact.load(),
            .batchFallback = g_runtime.batchFallback.load(),
            .batchRejected = g_runtime.batchRejected.load(),
            .configured = g_runtime.status.configured,
            .assetValid = g_runtime.status.assetValid,
            .shadowReady = g_runtime.status.shadowReady,
            .stickyWriteDisabled = g_runtime.stickyWriteDisabled.load(),
            .controlledCommitArmed = g_runtime.status.controlledCommitArmed,
            .continuousCommitArmed = g_runtime.status.continuousCommitArmed,
            .persistentCommitArmed = g_runtime.status.persistentCommitArmed,
            .persistentGainPercent = g_runtime.config.strict ? static_cast<unsigned>(100.F * g_runtime.config.profile.gain) :
                g_runtime.config.persistentGainPercent,
            .outsideCaptureApplied = g_runtime.outsideCaptureApplied.load(),
            .targetTimedUpdates = g_runtime.targetTimedUpdates.load(),
            .targetUpdateTotalNs = g_runtime.targetUpdateTotalNs.load(),
            .targetUpdateMaxNs = g_runtime.targetUpdateMaxNs.load(),
            .controlledBudget = g_runtime.controlled.Budget(),
            .controlledSelected = g_runtime.controlled.Selected(),
            .controlledState = static_cast<std::uint32_t>(g_runtime.controlled.State()),
            .controlledPassed = g_runtime.controlledPassed.load(),
            .controlledFailed = g_runtime.controlledFailed.load(),
            .recoveryPassed = g_runtime.recoveryPassed.load(),
            .recoveryFailed = g_runtime.recoveryFailed.load(),
            .stableUpdates = g_runtime.binding.Stable(),
            .lifecycleEpoch = g_runtime.lifecycleEpoch.load(),
            .observationSerial = g_runtime.binding.Serial(),
            .loadBlocked = g_runtime.loadBlocked.load(),
            .numericAttempts = g_runtime.numericAttempts.load(),
            .numericPassed = g_runtime.numericPassed.load(),
            .proxyShadowPrepared = g_runtime.proxyShadowPrepared.load(),
            .proxyShadowFailed = g_runtime.proxyShadowFailed.load(),
            .ownedCommitAttempts = g_runtime.ownedCommitAttempts.load(),
            .ownedCommitReady = g_runtime.ownedCommitReady.load(),
            .builtShadowPlans = g_runtime.builtShadowPlans.load(),
            .candidateShadowPlans = g_runtime.candidateShadowPlans.load(),
            .mergedExecutions = g_runtime.mergedExecutions.load(),
            .zeroNativeExecutions = g_runtime.zeroNativeExecutions.load(),
            .rejectedPlans = g_runtime.rejectedPlans.load(),
            .lastRecordCount = g_runtime.lastRecordCount.load(),
            .lastProxyWeightBits = g_runtime.lastProxyWeightBits.load()
        };
    }
}
