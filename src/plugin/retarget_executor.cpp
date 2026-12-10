#include "pch.h"

#include "retarget_executor.h"

#include "ferf/packed_basis.h"
#include "ferf/retarget_state.h"
#include "ferf/tri_resource.h"

#include <bcrypt.h>
#include <algorithm>
#include <bit>
#include <cmath>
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
            unsigned targetCandidates = 0;
            bool targetAmbiguous = false;
            bool resetEntered = false;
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

        struct DispatchState
        {
            bool active = false;
            bool target = false;
            bool bindingStable = false;
            bool topologyMatch = false;
            bool evaluatorCalled = false;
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
            std::uint32_t stableUpdates = 0;
            std::atomic<std::uint32_t> ownerThread{ 0 };
            std::atomic_bool stickyWriteDisabled{ false };
            std::atomic<std::uint64_t> shadowPlans{ 0 };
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
                shadowPlans.store(0);
                mergedExecutions.store(0);
                zeroNativeExecutions.store(0);
                rejectedPlans.store(0);
                lastRecordCount.store(0);
                lastProxyWeightBits.store(0);
            }
        };

        Runtime g_runtime;
        inline thread_local UpdateState t_update;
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

        bool ComputeTopology(void* a_geometry, std::uint32_t a_expectedVertices, std::uint64_t a_expected,
                             std::uint64_t& a_actual) noexcept
        {
            a_actual = 0;
            if (!a_geometry || a_expectedVertices == 0) {
                return false;
            }
            auto* shape = static_cast<RE::BSTriShape*>(a_geometry);
            if (shape->numVertices != a_expectedVertices || shape->numTriangles == 0 ||
                !shape->rendererData) {
                return false;
            }
            const auto* renderer = static_cast<const RE::BSGraphics::TriShape*>(shape->rendererData);
            const auto* indexBuffer = renderer ? renderer->indexBuffer : nullptr;
            if (!indexBuffer || !indexBuffer->data) {
                return false;
            }
            const auto count = static_cast<std::size_t>(shape->numTriangles) * 3;
            const auto available = indexBuffer->dataSize >= indexBuffer->dataOffset ?
                std::min<std::size_t>(indexBuffer->dataSize - indexBuffer->dataOffset,
                    indexBuffer->maxDataSize) : 0;
            if (count < 3 || available / count < 2 || available / count > 4 || available / count % 2) {
                return false;
            }
            const auto width = available / count;
            const auto* data = static_cast<const std::uint8_t*>(indexBuffer->data) + indexBuffer->dataOffset;
            auto hash = std::uint64_t{ 0xCBF29CE484222325ull };
            const auto mix = [&](std::uint8_t byte) { hash = (hash ^ byte) * 0x100000001B3ull; };
            for (std::size_t index = 0; index < count; ++index) {
                std::uint32_t value = 0;
                if (!ReadBytes(reinterpret_cast<std::uintptr_t>(data + index * width), &value, width) ||
                    value >= a_expectedVertices) {
                    return false;
                }
                for (unsigned byte = 0; byte < 4; ++byte) {
                    mix(static_cast<std::uint8_t>(value >> (byte * 8)));
                }
            }
            a_actual = hash;
            return a_actual == a_expected;
        }

        bool TokenMatches(
            void* a_node, void* a_geometry, void* a_morphData,
            std::uintptr_t a_table, std::uint32_t a_primaryCount, std::uintptr_t a_record) noexcept
        {
            auto& binding = g_runtime.binding;
            if (!binding.actorNode) {
                binding = { a_node, a_geometry, a_morphData, a_table, a_primaryCount, a_record };
                g_runtime.stableUpdates = 1;
                return false;
            }
            return binding.actorNode == a_node && binding.geometry == a_geometry &&
                binding.morphData == a_morphData && binding.table == a_table &&
                binding.primaryCount == a_primaryCount && binding.record == a_record;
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
                    a_weights[input] <= 0.0F || a_weights[input] > 1.0F) {
                    continue;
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
                        continue;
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
                if (auxiliary) {
                    std::uintptr_t entry = 0;
                    if (!ReadRaw(auxiliary + channel * sizeof(std::uintptr_t), entry)) {
                        return false;
                    }
                    if (entry != 0) {
                        a_resolved.auxiliarySupported = false;
                    }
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
                std::fabs(scale - g_runtime.assetRecord->scale) > 1e-12F) {
                return false;
            }
            const auto geometry = static_cast<RE::BSTriShape*>(a_geometry);
            return geometry && geometry->numVertices == g_runtime.asset.vertexCount;
        }

        bool PreflightBasis(void* a_geometry) noexcept
        {
            if (!a_geometry || !g_runtime.acquireGeometry || !g_runtime.releaseGeometry ||
                !t_update.basisValid || t_update.basisMask != 7 ||
                t_update.basisStride < 6 || t_update.basisStride > 60) {
                return false;
            }
            auto* dynamic = static_cast<std::uint8_t*>(g_runtime.acquireGeometry(a_geometry));
            if (!dynamic) {
                return false;
            }
            bool equal = true;
            for (std::size_t vertex = 0; vertex < g_runtime.asset.vertexCount && equal; ++vertex) {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    std::uint16_t actual = 0;
                    if (!ReadBytes(reinterpret_cast<std::uintptr_t>(dynamic + vertex * t_update.basisStride + axis * 2),
                            &actual, sizeof(actual)) ||
                        actual != t_update.basisExpected[vertex * 3 + axis]) {
                        equal = false;
                        break;
                    }
                }
            }
            g_runtime.releaseGeometry(a_geometry);
            return equal;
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
        if (a_config.write) {
            g_runtime.status.writeEligible = a_config.minimumStableUpdates > 0;
            g_runtime.status.reason = g_runtime.status.writeEligible ?
                "gates armed for live verification" : "MinimumStableUpdates is zero";
        } else {
            g_runtime.status.reason = "shadow-only";
        }
        return g_runtime.status;
    }

    void BeginUpdate(void* a_node) noexcept
    {
        t_update = {};
        t_dispatch = {};
        if (!g_runtime.status.configured) {
            return;
        }
        t_update.active = true;
        t_update.node = a_node;
        auto* form = RE::TESForm::GetFormByID(g_runtime.config.targetActorFormId);
        auto* ref = form ? form->IsReference() : nullptr;
        auto* faceNode = ref ? ref->GetFaceNodeSkinned() : nullptr;
        t_update.target = faceNode && a_node == faceNode;
    }

    void EndUpdate() noexcept
    {
        t_dispatch = {};
        t_update = {};
    }

    void BeginPart(void* a_shape) noexcept
    {
        if (!t_update.active || !t_update.target || !a_shape) {
            return;
        }
        auto* shape = static_cast<RE::BSTriShape*>(a_shape);
        const auto name = shape ? std::string_view(shape->name.c_str()) : std::string_view{};
        const bool matches = g_runtime.config.targetShapeName.empty() ?
            (g_runtime.assetVertexCount && shape->numVertices == g_runtime.assetVertexCount) :
            name == g_runtime.config.targetShapeName;
        if (matches) {
            if (t_update.currentShape && t_update.currentShape != a_shape) {
                t_update.targetAmbiguous = true;
                return;
            }
            ++t_update.targetCandidates;
            t_update.currentShape = a_shape;
            t_update.resetEntered = false;
            t_update.commitObserved = false;
            t_update.commitReturned = false;
            t_update.basisValid = false;
            t_update.basisMismatch = false;
            t_update.basisMask = 0;
            t_update.basisBase = 0;
            t_update.basisStride = 0;
        }
    }

    void EndPart() noexcept
    {
        // The part witness remains valid until the next ResolveHeadPart in
        // the same native update, because reset/head-batch are sibling calls.
    }

    void OnReset(void* a_shape) noexcept
    {
        if (t_update.target && t_update.currentShape && a_shape == t_update.currentShape) {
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
        t_update.commitOpen = t_update.target && t_update.currentShape && a_geometry == t_update.currentShape;
        t_update.commitObserved = t_update.commitOpen;
    }

    void OnCommitReturn(void* a_geometry) noexcept
    {
        if (t_update.commitOpen && a_geometry == t_update.currentShape) {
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
            if (!ReadBytes(reinterpret_cast<std::uintptr_t>(a_source) + vertex * a_sourceStride,
                    &expectedSource, sizeof(expectedSource)) ||
                !ReadBytes(reinterpret_cast<std::uintptr_t>(a_destination) + vertex * a_destinationStride,
                    &actual, sizeof(actual)) ||
                !std::isfinite(expectedSource) || actual != PackOgBasis(expectedSource)) {
                t_update.basisMismatch = true;
                return;
            }
            t_update.basisExpected[vertex * 3 + a_axis] = actual;
        }
        t_update.basisMask |= 1u << a_axis;
    }

    void OnDynamicCopy(void* a_source, void*, std::uint32_t a_count, std::uint32_t a_stride) noexcept
    {
        if (!t_dispatch.active || !t_dispatch.injected || !t_update.basisValid ||
            a_count != g_runtime.assetVertexCount || a_stride < 6 || a_stride > 60) {
            return;
        }
        for (std::size_t vertex = 0; vertex < a_count; ++vertex) {
            std::uint16_t actual[3]{};
            if (!ReadBytes(reinterpret_cast<std::uintptr_t>(a_source) + vertex * a_stride,
                    actual, sizeof(actual))) {
                g_runtime.stickyWriteDisabled.store(true);
                return;
            }
            for (std::size_t axis = 0; axis < 3; ++axis) {
                if (actual[axis] != t_update.basisExpected[vertex * 3 + axis]) {
                    g_runtime.stickyWriteDisabled.store(true);
                    return;
                }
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
        t_dispatch = {};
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
        for (std::uint32_t input = 0; input < std::min(a_count, kNativeChannelCount); ++input) {
            const auto channel = a_indices ? a_indices[input] : kNativeChannelCount;
            if (channel < kNativeChannelCount && std::isfinite(a_weights[input]) && a_weights[input] > 0.0F) {
                t_dispatch.sourceWeights[channel] = a_weights[input];
                t_dispatch.sourcePresent[channel] = true;
            }
        }
        t_dispatch.proxy = EvaluateSingleSource(
            g_runtime.graph, g_runtime.sourceChannel,
            t_dispatch.sourceWeights, t_dispatch.sourcePresent);
        if (!ResolveInputs(a_morphData, a_count, a_indices, a_weights, t_dispatch.resolved) ||
            !g_runtime.status.assetValid) {
            return;
        }
        std::uintptr_t table = 0;
        std::uint32_t primaryCount = 0;
        if (!ValidateProxyBinding(a_geometry, a_morphData, table, primaryCount, t_dispatch.proxyRecord)) {
            t_dispatch.proxyRecord = 0;
            return;
        }
        [[maybe_unused]] std::uint64_t topology = 0;
        t_dispatch.topologyMatch = ComputeTopology(
            a_geometry, g_runtime.asset.vertexCount, g_runtime.asset.topologyHash, topology);
        t_dispatch.bindingStable = TokenMatches(
            t_update.node, a_geometry, a_morphData, table, primaryCount, t_dispatch.proxyRecord);
        if (t_dispatch.bindingStable) {
            ++g_runtime.stableUpdates;
        } else {
            g_runtime.stableUpdates = 1;
        }
        t_dispatch.bindingStable = g_runtime.stableUpdates >= g_runtime.config.minimumStableUpdates;
    }

    bool TryEvaluator(
        std::uint32_t a_count,
        const void* a_records,
        const void* a_auxiliary,
        const float* a_weights,
        void* a_geometry,
        EvaluatorFn a_evaluator) noexcept
    {
        if (!t_dispatch.active || !t_dispatch.target || a_geometry != t_dispatch.geometry) {
            return false;
        }
        if (t_dispatch.evaluatorCalled) {
            if (t_dispatch.injected) {
                REX::CRITICAL("[FERF] retarget executor observed a second evaluator entry after injection");
                TerminateProcess(GetCurrentProcess(), ERROR_INVALID_STATE);
            }
            return false;
        }
        t_dispatch.evaluatorCalled = true;
        if (!t_update.resetEntered || !t_update.commitReturned || !t_update.basisValid ||
            g_runtime.stickyWriteDisabled.load() || !t_dispatch.proxyRecord ||
            !t_dispatch.resolved.recordsSupported || !t_dispatch.resolved.auxiliarySupported ||
            a_count != t_dispatch.resolved.count ||
            a_count > kNativeChannelCount || !a_records || !a_weights) {
            ++g_runtime.rejectedPlans;
            return false;
        }

        std::array<std::uintptr_t, kNativeChannelCount> records{};
        std::array<float, kNativeChannelCount> weights{};
        std::array<std::uintptr_t, kNativeChannelCount> auxiliary{};
        if (!ReadBytes(reinterpret_cast<std::uintptr_t>(a_records), records.data(), a_count * sizeof(std::uintptr_t)) ||
            !ReadBytes(reinterpret_cast<std::uintptr_t>(a_weights), weights.data(), a_count * sizeof(float))) {
            ++g_runtime.rejectedPlans;
            return false;
        }
        for (std::uint32_t index = 0; index < a_count; ++index) {
            if (records[index] != t_dispatch.resolved.records[index] ||
                weights[index] != t_dispatch.resolved.weights[index] ||
                records[index] == t_dispatch.proxyRecord) {
                ++g_runtime.rejectedPlans;
                return false;
            }
        }
        if (a_auxiliary) {
            if (!ReadBytes(reinterpret_cast<std::uintptr_t>(a_auxiliary), auxiliary.data(),
                    a_count * sizeof(std::uintptr_t))) {
                ++g_runtime.rejectedPlans;
                return false;
            }
            for (std::uint32_t index = 0; index < a_count; ++index) {
                if (auxiliary[index] != 0) {
                    ++g_runtime.rejectedPlans;
                    return false;
                }
            }
        }

        RetargetPlan plan;
        if (BuildAdditivePlan(
                std::span(records).first(a_count),
                std::span(weights).first(a_count),
                t_dispatch.proxyRecord,
                t_dispatch.proxy.weight,
                plan) != RetargetPlanError::None) {
            ++g_runtime.rejectedPlans;
            return false;
        }
        if (!plan.proxyIncluded) {
            return false;
        }
        g_runtime.shadowPlans.fetch_add(1);
        g_runtime.lastRecordCount.store(plan.count);
        g_runtime.lastProxyWeightBits.store(
            static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(t_dispatch.proxy.weight)));
        if (!t_dispatch.topologyMatch) {
            return false;
        }
        if (!g_runtime.config.write || !g_runtime.status.writeEligible ||
            g_runtime.stableUpdates < g_runtime.config.minimumStableUpdates) {
            return false;
        }

        std::array<std::uintptr_t, RetargetPlan::kCapacity> mergedRecords{};
        std::array<float, RetargetPlan::kCapacity> mergedWeights{};
        std::array<std::uintptr_t, RetargetPlan::kCapacity> mergedAuxiliary{};
        for (std::size_t index = 0; index < plan.count; ++index) {
            mergedRecords[index] = plan.records[index].recordAddress;
            mergedWeights[index] = plan.records[index].weight;
        }
        if (!PreflightBasis(a_geometry)) {
            g_runtime.stickyWriteDisabled.store(true);
            ++g_runtime.rejectedPlans;
            return false;
        }
        t_dispatch.injected = true;
        a_evaluator(
            static_cast<std::uint32_t>(plan.count),
            mergedRecords.data(),
            a_auxiliary ? mergedAuxiliary.data() : nullptr,
            mergedWeights.data(),
            a_geometry);
        g_runtime.mergedExecutions.fetch_add(1);
        return true;
    }

    void EndDispatch(EvaluatorFn a_evaluator) noexcept
    {
        if (t_dispatch.active && t_dispatch.target && !t_dispatch.evaluatorCalled &&
            t_dispatch.resolved.tableValid && t_dispatch.resolved.count == 0 &&
            t_dispatch.proxy.state == ProxyInputState::Positive &&
            t_dispatch.proxy.weight > 0.0F && t_dispatch.proxyRecord &&
            t_update.resetEntered && t_update.commitReturned && t_update.basisValid &&
            !g_runtime.stickyWriteDisabled.load()) {
            g_runtime.shadowPlans.fetch_add(1);
            g_runtime.lastRecordCount.store(1);
            g_runtime.lastProxyWeightBits.store(
                static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(t_dispatch.proxy.weight)));
            if (g_runtime.config.write && g_runtime.status.writeEligible &&
                g_runtime.stableUpdates >= g_runtime.config.minimumStableUpdates &&
                t_dispatch.topologyMatch && PreflightBasis(t_dispatch.geometry)) {
                std::array<std::uintptr_t, 1> records{ t_dispatch.proxyRecord };
                std::array<float, 1> weights{ t_dispatch.proxy.weight };
                t_dispatch.zeroFallback = true;
                a_evaluator(1, records.data(), nullptr, weights.data(), t_dispatch.geometry);
                g_runtime.zeroNativeExecutions.fetch_add(1);
            }
        }
        t_dispatch = {};
    }

    const Status& GetStatus() noexcept
    {
        return g_runtime.status;
    }

    bool WriteActive() noexcept
    {
        return g_runtime.config.write && g_runtime.status.writeEligible &&
            !g_runtime.stickyWriteDisabled.load();
    }

    void WriteManifest(std::ostream& a_output)
    {
        a_output << "  \"retarget\": {\n"
                 << "    \"configured\": " << (g_runtime.status.configured ? "true" : "false") << ",\n"
                 << "    \"assetValid\": " << (g_runtime.status.assetValid ? "true" : "false") << ",\n"
                 << "    \"shadowReady\": " << (g_runtime.status.shadowReady ? "true" : "false") << ",\n"
                 << "    \"writeEligible\": " << (g_runtime.status.writeEligible ? "true" : "false") << ",\n"
                 << "    \"stickyWriteDisabled\": " << (g_runtime.stickyWriteDisabled.load() ? "true" : "false") << ",\n"
                 << "    \"stableUpdates\": " << g_runtime.stableUpdates << ",\n"
                 << "    \"shadowPlans\": " << g_runtime.shadowPlans.load() << ",\n"
                 << "    \"mergedExecutions\": " << g_runtime.mergedExecutions.load() << ",\n"
                 << "    \"zeroNativeExecutions\": " << g_runtime.zeroNativeExecutions.load() << ",\n"
                 << "    \"rejectedPlans\": " << g_runtime.rejectedPlans.load() << ",\n"
                 << "    \"lastRecordCount\": " << g_runtime.lastRecordCount.load() << ",\n"
                 << "    \"lastProxyWeightBits\": " << g_runtime.lastProxyWeightBits.load() << "\n"
                 << "  },\n";
    }
}
