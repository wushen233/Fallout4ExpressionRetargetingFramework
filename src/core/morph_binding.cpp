#include "ferf/morph_binding.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ferf
{
    namespace
    {
        [[nodiscard]] bool IsDiff(const MorphRecordView& a_record) noexcept
        {
            return a_record.type == RecordType::Diff;
        }

        [[nodiscard]] std::size_t FindRecord(
            std::span<PlannedRecord> a_plan,
            std::size_t a_count,
            std::uintptr_t a_address) noexcept
        {
            for (std::size_t index = 0; index < a_count; ++index) {
                if (a_plan[index].proxy && a_plan[index].recordAddress == a_address) {
                    return index;
                }
            }
            return a_count;
        }
    }

    BindingError MorphCatalog::Add(MorphRecordView a_record)
    {
        if (_bound) {
            return BindingError::AlreadyBound;
        }
        if (a_record.name.empty()) {
            return BindingError::EmptyName;
        }
        if (a_record.recordAddress == 0) {
            return BindingError::NullRecord;
        }
        if (!a_record.hasData) {
            return BindingError::MissingData;
        }
        if (!IsDiff(a_record)) {
            return BindingError::UnsupportedRecordType;
        }
        if (a_record.layout != RecordLayout::Primary) {
            return BindingError::UnsupportedLayout;
        }
        if (a_record.packedVertexCount == 0 || a_record.packedVertexCount > a_record.modelVertexCount) {
            return BindingError::InvalidVertexCounts;
        }
        if (Find(a_record.name)) {
            return BindingError::DuplicateName;
        }
        if (std::ranges::any_of(_records, [&](const auto& record) {
                return record.recordAddress == a_record.recordAddress || record.ordinal == a_record.ordinal;
            })) {
            return BindingError::DuplicateRecord;
        }
        _records.push_back(std::move(a_record));
        return BindingError::None;
    }

    BindingError MorphCatalog::Bind(ResourceKey a_key, GeometryDomain a_domain)
    {
        if (_bound) {
            if (_key == a_key && _domain == a_domain) {
                return BindingError::None;
            }
            Clear();
            return BindingError::AlreadyBound;
        }
        if (a_key.resourceId == 0 || a_key.headPartId == 0 || a_key.generation == 0) {
            return BindingError::NotBound;
        }
        if (a_domain.vertexCount == 0 || a_domain.topologyHash == 0) {
            return BindingError::VertexDomainMismatch;
        }
        for (const auto& record : _records) {
            if (record.modelVertexCount != a_domain.vertexCount) {
                return BindingError::VertexDomainMismatch;
            }
        }
        _key = a_key;
        _domain = a_domain;
        _bound = true;
        return BindingError::None;
    }

    void MorphCatalog::Clear() noexcept
    {
        _records.clear();
        _key = {};
        _domain = {};
        _bound = false;
    }

    bool MorphCatalog::IsBound() const noexcept
    {
        return _bound;
    }

    const ResourceKey& MorphCatalog::Key() const noexcept
    {
        return _key;
    }

    const GeometryDomain& MorphCatalog::Domain() const noexcept
    {
        return _domain;
    }

    const MorphRecordView* MorphCatalog::Find(std::string_view a_name) const noexcept
    {
        for (const auto& record : _records) {
            if (record.name == a_name) {
                return &record;
            }
        }
        return nullptr;
    }

    std::span<const MorphRecordView> MorphCatalog::Records() const noexcept
    {
        return _records;
    }

    PlanError BatchPlanner::Build(
        const MorphCatalog& a_catalog,
        ResourceKey a_currentKey,
        GeometryDomain a_currentDomain,
        PlanMode a_mode,
        const std::array<bool, kNativeChannelCount>& a_replacedChannels,
        std::span<const NativeContribution> a_native,
        std::span<const Contribution> a_proxy,
        std::span<PlannedRecord> a_output,
        std::size_t a_maxRecords)
    {
        _lastPlan.clear();
        if (!a_catalog.IsBound()) {
            return PlanError::CatalogNotBound;
        }
        if (a_catalog.Key() != a_currentKey) {
            return PlanError::WrongResource;
        }
        if (a_catalog.Domain() != a_currentDomain) {
            return PlanError::VertexDomainMismatch;
        }
        const auto limit = std::min(a_output.size(), a_maxRecords);
        std::vector<PlannedRecord> pending;

        const auto append = [&](std::uintptr_t a_address,
                                float a_weight,
                                std::uint32_t a_sourceChannel,
                                bool a_proxy) -> PlanError {
            if (!std::isfinite(a_weight)) {
                return a_proxy ? PlanError::InvalidProxyWeight : PlanError::InvalidNativeWeight;
            }
            const auto existing = a_proxy ? FindRecord(pending, pending.size(), a_address) : pending.size();
            if (existing != pending.size()) {
                const auto combined = pending[existing].weight + a_weight;
                if (!std::isfinite(combined) || combined > 1.0F) {
                    return PlanError::WeightOverflow;
                }
                pending[existing].weight = combined;
                return PlanError::None;
            }
            if (pending.size() >= limit) {
                return PlanError::CapacityExceeded;
            }
            pending.push_back(PlannedRecord{
                a_address,
                a_weight,
                a_sourceChannel,
                a_proxy
            });
            return PlanError::None;
        };

        for (const auto& native : a_native) {
            if (native.sourceChannel >= kNativeChannelCount) {
                return PlanError::InvalidSourceChannel;
            }
            if (native.auxiliary != 0) {
                return PlanError::UnsupportedAuxiliary;
            }
            if (native.layout != RecordLayout::Primary) {
                return PlanError::UnsupportedLayout;
            }
            if (!std::ranges::any_of(a_catalog.Records(), [&](const auto& record) {
                    return record.recordAddress == native.recordAddress && record.ordinal == native.ordinal;
                })) {
                return PlanError::InvalidNativeRecord;
            }
            if (!std::isfinite(native.weight) || native.weight < 0.0F || native.weight > 1.0F) {
                return PlanError::InvalidNativeWeight;
            }
            if (a_mode == PlanMode::ReplaceMapped && a_replacedChannels[native.sourceChannel]) {
                continue;
            }
            const auto error = append(
                native.recordAddress,
                native.weight,
                native.sourceChannel,
                false);
            if (error != PlanError::None) {
                return error;
            }
        }

        for (const auto& proxy : a_proxy) {
            if (proxy.targetMorph.empty()) {
                return PlanError::UnknownTarget;
            }
            if (!std::isfinite(proxy.weight) || proxy.weight < 0.0F || proxy.weight > 1.0F) {
                return PlanError::InvalidProxyWeight;
            }
            const auto* record = a_catalog.Find(proxy.targetMorph);
            if (!record) {
                return PlanError::UnknownTarget;
            }
            if (!record->hasData) {
                return PlanError::MissingRecordData;
            }
            if (!IsDiff(*record)) {
                return PlanError::UnsupportedRecordType;
            }
            if (record->modelVertexCount > a_catalog.Domain().vertexCount) {
                return PlanError::VertexDomainMismatch;
            }
            const auto error = append(record->recordAddress, proxy.weight, 0, true);
            if (error != PlanError::None) {
                return error;
            }
        }

        _lastPlan = std::move(pending);
        std::ranges::copy(_lastPlan, a_output.begin());
        return PlanError::None;
    }

    std::span<const PlannedRecord> BatchPlanner::LastPlan() const noexcept
    {
        return _lastPlan;
    }

    void BatchPlanner::Clear() noexcept
    {
        _lastPlan.clear();
    }
}
