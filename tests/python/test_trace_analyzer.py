from __future__ import annotations

import os
import json
import subprocess
import sys
from dataclasses import replace
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from analysis.trace_analyzer import analyze, load_rows, controlled_weight_evidence, summarize_continuous  # noqa: E402


@pytest.fixture(scope="module")
def traces(tmp_path_factory):
    executable = os.getenv("FERF_TEST_EXE")
    if not executable:
        pytest.skip("set FERF_TEST_EXE to the built C++ test runner")
    prefix = tmp_path_factory.mktemp("ferf") / "trace"
    subprocess.run([executable, "--export-trace-fixtures", str(prefix)], check=True)
    manifest = json.loads(Path(f"{prefix}.manifest.json").read_text(encoding="utf-8"))
    from analysis.trace_analyzer import verify_batch_witness
    assert verify_batch_witness(manifest["retarget"]["batchWitnesses"][0])["status"] == 2
    assert manifest["schema"] == 3
    assert manifest["retarget"]["configured"] is True
    assert manifest["retarget"]["lifecycleEpoch"] == 2
    assert manifest["retarget"]["observationSerial"] == 1
    assert manifest["retarget"]["loadBlocked"] is False
    assert manifest["retarget"]["builtShadowPlans"] == 9
    assert manifest["retarget"]["candidateShadowPlans"] == 7
    assert manifest["retarget"]["writeEligible"] is False
    assert manifest["retarget"]["qualifiedShadowPlans"] == 0
    return {variant: load_rows(Path(f"{prefix}.{variant}.csv")) for variant in ("empty", "events", "full", "filtered", "invalid")}


def test_cpp_export_to_analyzer(traces):
    meta, rows = traces["empty"]
    assert analyze(rows, meta)["rows"] == 0
    assert meta["capture_epoch"] == 1
    meta, rows = traces["events"]
    assert meta["capture_epoch"] == 2
    assert {(row.indices, row.weights) for row in rows if row.native_snapshot} == {("2|17", "0.5|0.25"), ("2", "0.5")}
    assert {(row.indices, row.weights) for row in rows if not row.native_snapshot} == {("", "")}
    result = analyze(rows, meta)
    assert result["completeScopes"] == result["resetBatchScopes"] == 1
    assert result["correlatedHeadParts"] == 2
    assert result["unknownHeadPartCalls"] == 0
    assert len(result["strictWitnesses"]) == 2
    assert len(result["resourceWitnesses"]) == 2
    assert len(result["retargetDecodeWitnesses"]) == 2
    assert len(result["retargetDecodeAttempts"]) == 2
    assert all(w["explicitScopedDomain"] and not w["identityQualified"] for w in result["retargetDecodeWitnesses"])
    assert result["targetUpdateWitnesses"][0]["selection"] == "NODE_MISMATCH"
    assert result["targetUpdateWitnesses"][0]["queriedFaceNode"] == "99"
    assert len(result["targetPartWitnesses"]) == 2
    assert all(w["shapeName"] == "head" and w["domainMatch"] and not w["nodeMatch"]
               for w in result["targetPartWitnesses"])
    assert len(result["retargetPlanWitnesses"]) == 2
    assert len(result["topologyWitnesses"]) == 2
    assert len(result["lifetimeWitnesses"]) == 2
    assert len(result["numericWitnesses"]) == 2
    assert len(result["numericSummaryWitnesses"]) == 2
    assert len(result["ownedCommitWitnesses"]) == 2
    assert len(result["controlledCommitWitnesses"]) == 2
    assert len(result["controlledAdmissionWitnesses"]) == 2
    assert all(w["weightEvidenceConsistent"] and not w["scaled"] for w in result["controlledAdmissionWitnesses"])
    assert all(not w["substitutedReported"] for w in result["controlledCommitWitnesses"])
    assert [w["ownedReady"] for w in result["ownedCommitWitnesses"]] == [False, True]
    assert result["ownedCommitWitnesses"][1]["changedPackedComponents"] == 4
    assert all(not w["proxyExecuted"] and not w["qualified"] for w in result["ownedCommitWitnesses"])
    assert [w["proxyShadowStatus"] for w in result["numericWitnesses"]] == ["SKIPPED_OMITTED", "PREPARED"]
    assert all(w["numericSummaryConsistent"] for w in result["numericWitnesses"])
    assert result["numericWitnesses"][0]["hypotheticalMergedFloatHash"] is None
    assert result["numericWitnesses"][0]["hypotheticalMergedPackedHash"] is None
    assert all(w["nativeNumericExact"] and not w["proxyExecuted"] and not w["qualified"]
               for w in result["numericWitnesses"])
    assert [w["candidate"] for w in result["lifetimeWitnesses"]] == [False, True]
    assert all(w["exportedChainConsistent"] and w["runtimeChainConsistent"]
               and not w["ownershipQualified"] and w["actualHDPT"] == "UNKNOWN"
               for w in result["lifetimeWitnesses"])
    assert all(w["orderedMatch"] and w["indexWidth"] == 2 and not w["identityQualified"]
               for w in result["topologyWitnesses"])
    assert all(not witness["qualified"] for witness in result["retargetPlanWitnesses"])
    assert all(row["basisFirstVertexMatches"] and row["nonnullEvaluatorAuxSlots"] == 1
               for row in result["resourceWitnesses"])
    assert result["tokenLocalOmittedChannels"] == {17: 1}
    assert result["qualifiedDispatchSamples"][1]["channels"] == {2: 0.5}


@pytest.mark.parametrize("edit", ["cross_thread", "missing_root", "duplicate_id", "lost_pair", "lost_pair_unreported", "wrong_epoch", "exit_first", "wrong_parent"])
def test_adversarial_trace_integrity(traces, edit):
    metadata, original = traces["events"]
    meta, rows = dict(metadata), list(original)
    if edit == "cross_thread":
        rows[-1] = replace(rows[-1], thread=8)
    elif edit == "missing_root":
        rows = rows[1:-1]
        rows = [replace(row, sequence=index) for index, row in enumerate(rows, 1)]
        meta["published"] = len(rows)
    elif edit == "duplicate_id":
        rows[2] = replace(rows[2], event_id=rows[0].event_id)
    elif edit.startswith("lost_pair"):
        child = rows[1].event_id
        rows = [row for row in rows if row.event_id != child]
        rows = [replace(row, sequence=index) for index, row in enumerate(rows, 1)]
        meta.update(published=len(rows), dropped=2 if edit == "lost_pair" else 0)
    elif edit == "wrong_epoch":
        rows[-1] = replace(rows[-1], capture_epoch=3)
    elif edit == "exit_first":
        rows[0] = replace(rows[0], enter=False)
        rows[-1] = replace(rows[-1], enter=True)
    else:
        child = rows[1].event_id
        rows = [replace(row, parent_invocation=0) if row.event_id == child else row for row in rows]
    result = analyze(rows, meta)
    assert result["completeScopes"] == 0
    assert result["incompleteScopes"] == 1
    assert result["retargetDecodeWitnesses"] == []
    assert result["retargetPlanWitnesses"] == []
    assert result["topologyWitnesses"] == []
    assert result["lifetimeWitnesses"] == []
    assert result["numericWitnesses"] == []
    assert result["targetUpdateWitnesses"] == []
    assert result["targetPartWitnesses"] == []
    assert result["retargetDecodeAttempts"] == []
    assert result["correlatedHeadParts"] == 0


def test_full_buffer_stops_at_a_scope_boundary(traces):
    meta, rows = traces["full"]
    assert len(rows) == 4 and meta["overwritten"] == 0 and meta["full"] == 1
    assert meta["capacity_omitted_events"] == 2
    assert analyze(rows, meta)["completeScopes"] == 2


def test_atomic_scope_loss_and_filter_are_local(traces):
    meta, rows = traces["filtered"]
    assert meta["filtered_events"] == 2
    assert meta["lost_scopes"] == 1
    assert {row.thread for row in rows} == {7, 8}
    result = analyze(rows, meta)
    assert result["captureLoss"]
    assert result["completeScopes"] == 2


def test_snapshot_failures_and_explicit_zero(traces):
    meta, rows = traces["invalid"]
    result = analyze(rows, meta)
    assert result["snapshotStatusCounts"] == {1: 1, 2: 1, 3: 1, 4: 1, 5: 1, 6: 1}
    sample, = result["qualifiedDispatchSamples"]
    assert sample["channels"] == {2: 0.0}
    assert sample["semantics"] == "single_local"


def test_cpp_sparse_shadow_replay():
    executable = os.getenv("FERF_TEST_EXE")
    if not executable:
        pytest.skip("set FERF_TEST_EXE to the built C++ test runner")
    result = subprocess.run([executable, "--replay-shadow"], input="2 2 0.25 17 0.5\n1 17 0.5\n1 2 0\n0\n",
                            text=True, capture_output=True, check=True)
    assert result.stdout.split() == ["4", "1", "2", "1"]


def test_decode_domain_rejection_is_not_a_qualified_witness(traces):
    metadata, original = traces["events"]
    rows = [replace(row, dispatch_geometry="999") if row.site == 14 else row for row in original]
    result = analyze(rows, metadata)
    assert result["completeScopes"] == 1
    assert len(result["retargetDecodeAttempts"]) == 2
    assert result["retargetDecodeWitnesses"] == []


def test_topology_association_rejects_wrong_geometry(traces):
    metadata, original = traces["events"]
    rows = [replace(row, dispatch_geometry="999") if row.site == 19 else row for row in original]
    result = analyze(rows, metadata)
    assert result["completeScopes"] == 1
    assert result["topologyWitnesses"] == []


def test_topology_nonordered_not_exact(traces):
    metadata, original = traces["events"]
    rows = [replace(row, flag=2) if row.site in (18, 19) else row for row in original]
    result = analyze(rows, metadata)
    assert len(result["topologyWitnesses"]) == 2
    assert all(w["status"] == "ORIENTED_MULTISET" and not w["orderedMatch"]
               for w in result["topologyWitnesses"])


def test_lifetime_witness_wrong_parent_domain(traces):
    meta, original = traces["events"]
    rows = [replace(r, dispatch_geometry="999") if r.site == 21 else r for r in original]
    assert analyze(rows, meta)["lifetimeWitnesses"] == []


def test_lifetime_chain_change_is_not_exported_consistency(traces):
    meta, original = traces["events"]
    rows = [replace(r, auxiliary="999") if r.site == 21 and r.flag >> 4 == 3 else r for r in original]
    result = analyze(rows, meta)
    assert len(result["lifetimeWitnesses"]) == 2
    assert all(not w["exportedChainConsistent"] and not w["ownershipQualified"]
               for w in result["lifetimeWitnesses"])


def test_numeric_mismatch_does_not_qualify(traces):
    meta, original = traces["events"]
    rows = [replace(r, flag=9, shape="1", auxiliary="555") if r.site == 24 else r for r in original]
    result = analyze(rows, meta)
    assert len(result["numericWitnesses"]) == 2
    assert all(not w["nativeNumericExact"] and w["packedMismatchCount"] == 1
               for w in result["numericWitnesses"])


def test_numeric_wrong_domain_rejected(traces):
    meta, original = traces["events"]
    rows = [replace(r, dispatch_geometry="999") if r.site == 24 else r for r in original]
    assert analyze(rows, meta)["numericWitnesses"] == []


def test_numeric_explicit_zero_is_not_omission(traces):
    meta, original = traces["events"]
    rows = [replace(r, shape="1", flag=130) if r.site == 25 and r.shape == "0"
            else replace(r, auxiliary=str(1 << 32)) if r.site == 15 and r.auxiliary == "0"
            else r for r in original]
    result = analyze(rows, meta)
    first = result["numericWitnesses"][0]
    assert first["nativeNumericExact"] and first["numericSummaryConsistent"]
    assert first["proxyShadowStatus"] == "SKIPPED_ZERO"
    assert first["hypotheticalMergedFloatHash"] is None


def test_numeric_summary_wrong_domain_not_accepted(traces):
    meta, original = traces["events"]
    rows = [replace(r, dispatch_geometry="999") if r.site == 25 else r for r in original]
    result = analyze(rows, meta)
    assert result["numericSummaryWitnesses"] == []
    assert all(w["numericSummaryConsistent"] is False for w in result["numericWitnesses"])


@pytest.mark.parametrize("field,value", [("shape","8"), ("node",str((1 << 32) | 2)),
    ("base","9999"), ("resource_argument","9999"), ("geometry","999")])
def test_owned_commit_mismatch_never_ready(traces, field, value):
    meta, original = traces["events"]
    rows = [replace(r, **{field: value}) if r.site == 26 and r.flag & 128 else r for r in original]
    result = analyze(rows, meta)
    assert not any(w["ownedReady"] for w in result["ownedCommitWitnesses"])


def test_owned_commit_wrong_domain_rejected(traces):
    meta, original = traces["events"]
    rows = [replace(r, dispatch_geometry="999") if r.site == 26 else r for r in original]
    assert analyze(rows, meta)["ownedCommitWitnesses"] == []


@pytest.mark.parametrize('persistent', [False, True])
def test_controlled_application_distinguished_from_native_exact(traces, persistent):
    meta, original = traces["events"]
    # Turn the positive fixture into a substituted packed result. Paired
    # records and all other domain/identity witnesses remain intact.
    batch = next(r.parent_invocation for r in original if r.site == 26 and r.flag & 128)
    evaluator = next(r.event_id for r in original if r.site == 10 and r.parent_invocation == batch)
    effective = 0x3E000000 if persistent else 0x3CCCCCCD
    def edit(r):
        if r.event_id == batch and r.enter:
            return replace(r, indices="41", weights="0.5")
        if r.parent_invocation == evaluator and r.site == 24:
            return replace(r, flag=11, shape="4", auxiliary="2002")
        if r.parent_invocation != batch:
            return r
        if r.site == 25:
            return replace(r, flag=3, resource_argument=str(0x10B))
        if r.site == 26:
            return replace(r, flag=65)
        if r.site == 22:
            return replace(r, flag=127)
        if r.site == 15:
            return replace(r, flag=207, auxiliary=str((2 << 32) | effective))
        if r.site == 27:
            return replace(r, flag=133, base="2002", resource_argument="2002", auxiliary=str(effective))
        if r.site == 28:
            return replace(r, shape="27", flag=2 if persistent else 1, base=str(0x3F000000), resource_argument=str(effective), auxiliary=str(0x3E800000 if persistent else 0x3D4CCCCD))
        if r.site == 29 and persistent:
            return replace(r, shape="1", auxiliary="1", flag=0xE2, count=0)
        return r
    rows = [edit(r) for r in original]
    result = analyze(rows, meta)
    assert result["controlledCommitWitnesses"][1]["appliedExact"]
    assert result["controlledCommitWitnesses"][1]["admissionGate"] == "ADMITTED"
    assert result["controlledCommitWitnesses"][1]["admissionEvidenceConsistent"]
    if persistent:
        sessions = result["persistentSessionWitnesses"]
        assert len(sessions) == 1 and sessions[0]["appliedExact"] and sessions[0]["selected"] == 1
        assert not result["continuousSessionWitnesses"]
    bad_weight = [replace(r, base=str(0x3F800000)) if r.site == 28 and r.flag in (1, 2) else r for r in rows]
    assert not any(w["appliedExact"] for w in analyze(bad_weight, meta)["controlledCommitWitnesses"])
    assert not result["numericWitnesses"][1]["nativeNumericExact"]
    assert result["numericWitnesses"][1]["proxyExecuted"]
    bad = [replace(r, resource_argument="999") if r.site == 27 and r.flag & 128 else r for r in rows]
    assert not any(w["appliedExact"] for w in analyze(bad, meta)["controlledCommitWitnesses"])


def test_controlled_recovery_requires_native_exact(traces):
    meta, original = traces["events"]
    rows = [replace(r, flag=7) if r.site == 27 and r.auxiliary == "0" else r for r in original]
    assert analyze(rows, meta)["controlledCommitWitnesses"][0]["recoveryExact"]
    rows = [replace(r, flag=9) if r.site == 24 else r for r in rows]
    assert not any(w["recoveryExact"] for w in analyze(rows, meta)["controlledCommitWitnesses"])


@pytest.mark.parametrize("raw", [0.0, 0.06, 0.17, 0.5, 1.0])
def test_controlled_scaled_weight_bits(raw):
    import struct
    bits = lambda v: struct.unpack("<I", struct.pack("<f", v))[0]
    f32 = lambda v: struct.unpack("<f", struct.pack("<f", v))[0]
    effective = bits(f32(raw) * f32(0.05))
    assert controlled_weight_evidence(bits(raw), effective, bits(0.05), True)
    assert not controlled_weight_evidence(bits(raw), effective ^ 1, bits(0.05), True)
    assert not controlled_weight_evidence(bits(raw), effective, bits(1.0), True)
    assert controlled_weight_evidence(bits(raw), bits(raw), bits(1.0), False)


@pytest.mark.parametrize("raw_bits", [0x7FC00000, 0x7F800000, 0xBF800000, 0x40000000, -1, 1 << 32])
def test_controlled_invalid_weight_bits(raw_bits):
    assert not controlled_weight_evidence(raw_bits, 0, 0x3D4CCCCD, True)


def test_continuous_run_budget_recovery_and_gaps():
    def sample(i, recover=False):
        return dict(epoch=1, scope=i, lifecycleEpoch=3, bindingSerial=1, thread=7,
                    node="12", geometry="42", morphData="123", state=3 if recover else 2,
                    selected=16 if recover else i, passed=16 if recover else i, budget=16,
                    weightBits=i, appliedExact=not recover, recoveryExact=recover)
    data = [sample(i) for i in range(1,17)] + [sample(17,True)]
    result = summarize_continuous(data, list(range(1,18)))
    assert len(result) == 1 and result[0]["completeBudgetAndRecovery"]
    assert result[0]["distinctEffectiveWeights"] == 16
    assert not any(r["completeBudgetAndRecovery"] for r in summarize_continuous(data[:6]+data[7:],list(range(1,18))))
    changed = [dict(s,bindingSerial=2) if s["scope"] == 9 else s for s in data]
    assert not any(r["completeBudgetAndRecovery"] for r in summarize_continuous(changed,list(range(1,18))))
    assert not any(r["completeBudgetAndRecovery"] for r in summarize_continuous(data[:-1],list(range(1,18))))


@pytest.mark.parametrize("percent", [1, 5, 10, 25])
def test_persistent_gain_evidence(percent):
    import struct
    bits = lambda v: struct.unpack("<I", struct.pack("<f", v))[0]
    f32 = lambda v: struct.unpack("<f", struct.pack("<f", v))[0]
    gain = f32(percent / 100)
    raw = f32(0.75)
    assert controlled_weight_evidence(bits(raw), bits(raw * gain), bits(gain), True, True)
    assert not controlled_weight_evidence(bits(raw), bits(raw * gain), bits(gain), False, True)
    assert not controlled_weight_evidence(bits(raw), bits(raw * 0.5), bits(0.5), True, True)


def test_strict_batch_evidence():
    from analysis.trace_analyzer import verify_batch_witness, timing_percentiles
    inputs = [0] * 54
    inputs[41] = 0x3f800000
    w = dict(profile="Shinano-R12-v1", sequence=2, present=(1 << 41) | (1 << 18),
             positive=1 << 41, active=3, count=2, inputs=inputs, weights=[0x3e800000, 0x3e000000],
             native=1, production=2, reference=2, expected=3, actual=3, resource=4,
             epoch=1, serial=1, route=2, status=1, reason="none", floatMismatch=0, packedMismatch=0)
    assert verify_batch_witness(w)["verified"]
    for key, value in dict(positive=0, present=0, weights=[1, 2], active=1, route=1, status=0,
                           actual=9, reference=4, serial=0, packedMismatch=1).items():
        with pytest.raises(ValueError):
            verify_batch_witness({**w, key: value})
    assert timing_percentiles(dict(buckets=[0]*10+[95, 4, 1, 0], count=100))["p99UpperUs"] == 2048
