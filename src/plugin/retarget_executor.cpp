#include "pch.h"

#include "retarget_executor.h"

#include "ferf/packed_basis.h"
#include "ferf/packed_diff.h"
#include "ferf/retarget_state.h"
#include "ferf/tri_resource.h"
#include "ferf/topology.h"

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
            std::array<std::uintptr_t, kNativeChannelCount> records{};
            std::array<float, kNativeChannelCount> weights{};
            std::uint32_t count = 0;
            bool tableValid = false;
            bool recordsSupported = true;
            bool auxiliarySupported = true;
            bool secondarySeen = false;
        };

        struct UpdateState
        {
            bool active = false;
            bool target = false;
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

        struct DispatchState
        {
            bool active = false;
            bool target = false;
            bool bindingStable = false;
            bool topologyMatch = false;
            bool planBuilt = false;
            TopologyEvidence topology;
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
            ProxyEvalResult proxy;
            std::uintptr_t proxyRecord = 0;
            ResolvedInputs resolved;
        };

        struct BindingTokens
        {
            void* actorNode = nullptr;
            void* geometry = nullptr;
            void* morphData = nullptr;
            std::uintptr_t table = 0;
            std::uint32_t primaryCount = 0;
            std::uintptr_t record = 0;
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

            NameProbe proxyName;
            LockFn acquireGeometry = nullptr;
            UnlockFn releaseGeometry = nullptr;
            BindingTokens binding;
            std::mutex bindingMutex;
            std::uint32_t stableUpdates = 0;
            std::atomic<std::uint32_t> ownerThread{ 0 };
            std::atomic_bool stickyWriteDisabled{ false };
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
                proxyName = NameProbe{};
                acquireGeometry = nullptr;
                releaseGeometry = nullptr;
                binding = {};
                stableUpdates = 0;
                ownerThread.store(0);
                stickyWriteDisabled.store(false);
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
        inline thread_local std::array<std::uint8_t, kMaxTargetVertices * 7> t_packedScratch;
        inline thread_local std::array<std::uint8_t, 256 * 1024> t_topologyScratch;
        constexpr std::size_t kMaxTopologyTriangles = 16384;
        inline thread_local std::array<std::uint64_t, kMaxTopologyTriangles> t_expectedTriangles, t_actualTriangles;
        inline thread_local DispatchState t_dispatch;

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

        bool TokenMatches(
            void* a_node, void* a_geometry, void* a_morphData,
            std::uintptr_t a_table, std::uint32_t a_primaryCount, std::uintptr_t a_record) noexcept
        {
            const std::unique_lock lock(g_runtime.bindingMutex, std::try_to_lock);
            if (!lock) { return false; }
            auto& binding = g_runtime.binding;
            if (binding.actorNode != a_node || binding.geometry != a_geometry ||
                binding.morphData != a_morphData || binding.table != a_table ||
                binding.primaryCount != a_primaryCount || binding.record != a_record) {
                binding = { a_node, a_geometry, a_morphData, a_table, a_primaryCount, a_record };
                g_runtime.stableUpdates = 1;
            } else if (g_runtime.stableUpdates < g_runtime.config.minimumStableUpdates) {
                ++g_runtime.stableUpdates;
            }
            return g_runtime.stableUpdates >= g_runtime.config.minimumStableUpdates;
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
                std::uint32_t index = kSecondaryLimit;
                for (std::size_t mapOffset = 0; mapOffset + 1 < channelMap.size(); mapOffset += 2) {
                    if (channelMap[mapOffset] == channel) {
                        index = channelMap[mapOffset + 1];
                        break;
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
        config.discovery = GetPrivateProfileIntW(L"Retarget", L"RetargetDiscovery", 0, path.c_str()) == 1;
        config.requireReset = GetPrivateProfileIntW(L"Retarget", L"RequireResetEachUpdate", 1, path.c_str()) == 1;
        config.targetShapeName = ReadProfileString(L"TargetShapeName", L"", path);
        config.proxyTriPath = ReadProfileString(L"ProxyTriPath", L"", path);
        config.proxyTriSha256 = ReadProfileString(L"ProxyTriSha256", L"", path);
        config.proxyRecordName = ReadProfileString(L"ProxyRecordName", L"FERF_Test_Mouth_Open", path);
        config.sourceChannelName = ReadProfileString(L"ProxySourceChannel", L"JawOpen", path);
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
        g_runtime.assetVertexCount = g_runtime.asset.vertexCount;
        g_runtime.status.assetValid = true;
        g_runtime.status.shadowReady = true;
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
        g_runtime.status.reason = "shadow-only; proxy writes locked";
        return g_runtime.status;
    }

    bool BeginUpdate(void* a_node, diagnostics::TraceEvent& witness) noexcept
    {
        if (++t_updateDepth != 1) { return false; }
        t_update = {};
        t_dispatch = {};
        if (!g_runtime.status.configured) { return false; }
        t_update.active = true;
        t_update.node = a_node;
        auto* form = RE::TESForm::GetFormByID(g_runtime.config.targetActorFormId);
        auto* ref = form && form->IsActor() ? form->IsReference() : nullptr;
        auto* faceNode = ref ? ref->GetFaceNodeSkinned() : nullptr;
        t_update.target = faceNode && a_node == faceNode;
        if (ref) {
            const auto* actor = static_cast<RE::Actor*>(ref);
            t_update.actor = actor->GetFormID();
            t_update.race = actor->race ? actor->race->GetFormID() : 0;
        }
        witness.site = diagnostics::Site::TargetUpdate;
        witness.node = reinterpret_cast<std::uintptr_t>(a_node);
        witness.shape = reinterpret_cast<std::uintptr_t>(faceNode);
        witness.geometry = reinterpret_cast<std::uintptr_t>(form);
        witness.base = (static_cast<std::uint64_t>(t_update.actor) << 32) | t_update.race;
        witness.count = g_runtime.config.targetActorFormId;
        witness.flag = !form ? 2 : !ref ? 3 : !faceNode ? 4 : !t_update.target ? 5 : 1;
        return true;
    }

    void EndUpdate() noexcept
    {
        if (--t_updateDepth != 0) { return; }
        t_dispatch = {};
        t_update = {};
    }

    bool BeginPart(void* a_shape, diagnostics::TraceEvent& witness) noexcept
    {
        if (t_updateDepth != 1 || !t_update.active) { return false; }
        // Reset the part-local witness on every resolver, including rejections.
        // A matching vertex domain is allowed for read-only basis evidence only.
        t_update.resolvedMorphData = nullptr;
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
        // Three numeric columns carry at most 24 UTF-8 bytes, no new CSV schema.
        std::array<std::uint64_t, 3> nameBytes{};
        const auto length = std::min(name.size(), sizeof(nameBytes));
        if (length) { std::memcpy(nameBytes.data(), name.data(), length); }
        witness.base = nameBytes[0];
        witness.resourceArgument = nameBytes[1];
        witness.auxiliary = nameBytes[2];
        if (name.size() > sizeof(nameBytes)) { witness.flag |= 8; }
        if (!rawName) { witness.flag |= 64; }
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
        if (t_updateDepth == 1) { t_update.resolvedMorphData = morphData; }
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
        return result(1);
    }

    void BeginDispatch(
        void* a_morphData,
        std::uint32_t a_count,
        const std::uint32_t* a_indices,
        const float* a_weights,
        void* a_geometry) noexcept
    {
        if (t_updateDepth != 1) { return; }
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
            !g_runtime.status.configured) {
            return;
        }
        t_dispatch.active = true;
        t_dispatch.target = true;
        t_dispatch.morphData = a_morphData;
        t_dispatch.geometry = a_geometry;
        t_dispatch.inputCount = a_count;
        if (a_count > kNativeChannelCount || !a_indices || !a_weights) {
            t_dispatch = {};
            return;
        }
        for (std::uint32_t input = 0; input < a_count; ++input) {
            const auto channel = a_indices ? a_indices[input] : kNativeChannelCount;
            if (channel >= kNativeChannelCount || t_dispatch.sourcePresent[channel] ||
                !std::isfinite(a_weights[input]) || a_weights[input] < 0.0F || a_weights[input] > 1.0F) {
                t_dispatch = {};
                return;
            }
            {
                t_dispatch.sourceWeights[channel] = a_weights[input];
                t_dispatch.sourcePresent[channel] = true;
            }
        }
        t_dispatch.proxy = EvaluateSingleSource(
            g_runtime.graph, g_runtime.sourceChannel,
            t_dispatch.sourceWeights, t_dispatch.sourcePresent);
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
        t_dispatch.bindingStable = TokenMatches(
            t_update.node, a_geometry, a_morphData, table, primaryCount, t_dispatch.proxyRecord);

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

    bool EndDispatch(diagnostics::TraceEvent& witness, diagnostics::TraceEvent& topology,
                     diagnostics::TraceEvent& comparison) noexcept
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
        const bool candidate = t_dispatch.planBuilt && (zero || (t_dispatch.evaluatorEntries == 1 &&
            t_dispatch.prefixMatch && t_dispatch.actualAuxEligible && t_dispatch.decodeBasis == 1)) && backendMatch &&
            t_dispatch.proxyRecord && t_dispatch.topologyMatch && t_dispatch.bindingStable &&
            t_update.resetEntered && t_update.commitReturned && t_update.basisValid &&
            t_dispatch.proxy.state == ProxyInputState::Positive && !g_runtime.stickyWriteDisabled.load();
        if (candidate) { g_runtime.candidateShadowPlans.fetch_add(1); }
        else if (t_dispatch.proxy.state == ProxyInputState::Positive) { g_runtime.rejectedPlans.fetch_add(1); }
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

    const Status& GetStatus() noexcept
    {
        return g_runtime.status;
    }

    bool WriteActive() noexcept
    {
        return false;
    }

    diagnostics::RetargetManifestSnapshot ManifestSnapshot()
    {
        const std::lock_guard lock(g_runtime.bindingMutex);
        return {
            .configured = g_runtime.status.configured,
            .assetValid = g_runtime.status.assetValid,
            .shadowReady = g_runtime.status.shadowReady,
            .stickyWriteDisabled = g_runtime.stickyWriteDisabled.load(),
            .stableUpdates = g_runtime.stableUpdates,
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
