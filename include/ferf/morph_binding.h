#pragma once

#include "ferf/channel_catalog.h"
#include "ferf/retarget.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ferf
{
    enum class RecordLayout : std::uint8_t
    {
        Primary,
        Secondary
    };

    enum class RecordType : std::uint8_t
    {
        Diff = 0,
        Stat = 1,
        Other = 0xFF
    };

    enum class BindingError : std::uint8_t
    {
        None,
        EmptyName,
        DuplicateName,
        NullRecord,
        MissingData,
        UnsupportedRecordType,
        InvalidVertexCounts,
        VertexDomainMismatch,
        NotBound,
        AlreadyBound,
        UnsupportedLayout,
        DuplicateRecord
    };

    struct ResourceKey
    {
        std::uint64_t resourceId = 0;
        std::uint64_t headPartId = 0;
        std::uint32_t generation = 0;

        [[nodiscard]] friend bool operator==(const ResourceKey&, const ResourceKey&) = default;
    };

    struct GeometryDomain
    {
        std::uint32_t vertexCount = 0;
        std::uint64_t topologyHash = 0;

        [[nodiscard]] friend bool operator==(const GeometryDomain&, const GeometryDomain&) = default;
    };

    struct MorphRecordView
    {
        std::string name;
        RecordLayout layout = RecordLayout::Primary;
        RecordType type = RecordType::Diff;
        std::uint32_t ordinal = 0;
        std::uint32_t packedVertexCount = 0;
        std::uint32_t modelVertexCount = 0;
        std::uintptr_t recordAddress = 0;
        bool hasData = false;
    };

    class MorphCatalog
    {
    public:
        [[nodiscard]] BindingError Add(MorphRecordView a_record);
        [[nodiscard]] BindingError Bind(ResourceKey a_key, GeometryDomain a_domain);
        void Clear() noexcept;

        [[nodiscard]] bool IsBound() const noexcept;
        [[nodiscard]] const ResourceKey& Key() const noexcept;
        [[nodiscard]] const GeometryDomain& Domain() const noexcept;
        [[nodiscard]] const MorphRecordView* Find(std::string_view a_name) const noexcept;
        [[nodiscard]] std::span<const MorphRecordView> Records() const noexcept;

    private:
        ResourceKey _key;
        GeometryDomain _domain;
        bool _bound = false;
        std::vector<MorphRecordView> _records;
    };

    enum class PlanMode : std::uint8_t
    {
        Additive,
        ReplaceMapped
    };

    struct NativeContribution
    {
        std::uintptr_t recordAddress = 0;
        float weight = 0.0F;
        std::uint32_t sourceChannel = 0;
        std::uint32_t ordinal = 0;
        RecordLayout layout = RecordLayout::Primary;
        std::uintptr_t auxiliary = 0;
    };

    struct PlannedRecord
    {
        std::uintptr_t recordAddress = 0;
        float weight = 0.0F;
        std::uint32_t sourceChannel = 0;
        bool proxy = false;
    };

    enum class PlanError : std::uint8_t
    {
        None,
        CatalogNotBound,
        InvalidSourceChannel,
        InvalidNativeRecord,
        InvalidNativeWeight,
        InvalidProxyWeight,
        UnknownTarget,
        MissingRecordData,
        UnsupportedRecordType,
        VertexDomainMismatch,
        CapacityExceeded,
        WeightOverflow,
        WrongResource,
        UnsupportedLayout,
        UnsupportedAuxiliary
    };

    class BatchPlanner
    {
    public:
        [[nodiscard]] PlanError Build(
            const MorphCatalog& a_catalog,
            ResourceKey a_currentKey,
            GeometryDomain a_currentDomain,
            PlanMode a_mode,
            const std::array<bool, kNativeChannelCount>& a_replacedChannels,
            std::span<const NativeContribution> a_native,
            std::span<const Contribution> a_proxy,
            std::span<PlannedRecord> a_output,
            std::size_t a_maxRecords = 512);

        [[nodiscard]] std::span<const PlannedRecord> LastPlan() const noexcept;
        void Clear() noexcept;

    private:
        std::vector<PlannedRecord> _lastPlan;
    };
}
