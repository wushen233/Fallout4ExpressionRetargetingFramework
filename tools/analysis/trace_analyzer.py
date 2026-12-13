#!/usr/bin/env python3
"""Analyze a FERF bounded runtime trace CSV."""

from __future__ import annotations

import argparse
import csv
import json
import math
import struct
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

SITE_NAMES = {
    0: "ResetCall1",
    1: "ResetCall2",
    2: "NormalCommit",
    3: "FeatureCommit",
    4: "HeadBatch",
    5: "BatchDispatch",
    6: "SingleDispatch",
    7: "AnimationUpdate",
    8: "ForceResetUpdate",
    9: "ResolveHeadPart",
    10: "GeometryEvaluator",
    11: "BasisX",
    12: "BasisY",
    13: "BasisZ",
    14: "RetargetDecode",
    15: "RetargetPlan",
    16: "TargetUpdate",
    17: "TargetPart",
    18: "TopologyBuffer",
    19: "TopologyCompare",
    20: "DeclaredHeadPart",
    21: "ResourceChain",
    22: "LifetimeBinding",
    23: "NumericFloat",
    24: "NumericPacked",
    25: "NumericSummary",
    26: "OwnedCommit",
    27: "ControlledCommit",
    28: "ControlledAdmission",
    29: "ContinuousSession",
}


@dataclass(frozen=True)
class Row:
    sequence: int
    event_id: int
    scope: int
    parent_invocation: int
    nesting: int
    thread: int
    site: int
    enter: bool
    shape: str
    geometry: str
    morph_data: str
    base: str
    resource_argument: str
    auxiliary: str
    count: int
    flag: int
    native_snapshot: bool
    indices: str
    weights: str
    generation: str
    buffer: str
    capture_epoch: int
    node: str
    dispatch_geometry: str
    head_part: int
    snapshot_status: int = 0
    scope_size: int = 0


def controlled_weight_evidence(raw_bits: int, effective_bits: int, gain_bits: int, scaled: bool, persistent: bool = False) -> bool:
    if any(not 0 <= v <= 0xFFFFFFFF for v in (raw_bits, effective_bits, gain_bits)):
        return False
    raw, effective, gain = (struct.unpack("<f", struct.pack("<I", v))[0]
                            for v in (raw_bits, effective_bits, gain_bits))
    if not all(math.isfinite(v) for v in (raw, effective, gain)) or not 0 <= raw <= 1:
        return False
    expected_gain_bits = 0x3D4CCCCD if scaled else 0x3F800000
    if persistent:
        allowed = {struct.unpack('<I', struct.pack('<f', p / 100))[0] for p in range(1, 26)}
        if not scaled or gain_bits not in allowed:
            return False
    elif gain_bits != expected_gain_bits:
        return False
    expected = struct.unpack("<I", struct.pack("<f", raw * gain))[0]
    return expected == effective_bits and 0 <= effective <= gain


def summarize_continuous(samples, target_scopes):
    # Each run is within one exported capture. No inference across missing
    # target roots or across capture epochs. An exact recovery closes a run.
    ranks = {scope: i for i, scope in enumerate(target_scopes)}
    runs = []
    active = None
    for s in samples:
        rank = ranks.get(s["scope"])
        if rank is None:
            active = None
            continue
        identity = (s["epoch"], s["lifecycleEpoch"], s["bindingSerial"], s["thread"],
                    s["node"], s["geometry"], s["morphData"])
        if s["appliedExact"] and s["state"] == 2 and s["selected"] == s["passed"]:
            if active is None or active["identity"] != identity or rank != active["lastRank"] + 1 or s["selected"] != active["lastSelected"] + 1:
                active = {"identity": identity, "firstSelected": s["selected"], "lastSelected": s["selected"],
                          "lastRank": rank, "applicationScopes": [], "weightBits": [],
                          "recoveryScope": None, "budget": s["budget"]}
                runs.append(active)
            active["lastSelected"] = s["selected"]
            active["lastRank"] = rank
            active["applicationScopes"].append(s["scope"])
            active["weightBits"].append(s["weightBits"])
        elif (active is not None and s["recoveryExact"] and s["state"] == 3 and
              active["identity"] == identity and rank == active["lastRank"] + 1 and
              s["selected"] == active["lastSelected"] == s["passed"]):
            active["recoveryScope"] = s["scope"]
            active = None
        else:
            active = None
    return [{"epoch": r["identity"][0], "applicationScopes": r["applicationScopes"],
             "firstSelected": r["firstSelected"], "lastSelected": r["lastSelected"],
             "applications": len(r["applicationScopes"]), "distinctEffectiveWeights": len(set(r["weightBits"])),
             "recoveryScope": r["recoveryScope"], "budget": r["budget"],
             "completeBudgetAndRecovery": r["firstSelected"] == 1 and r["lastSelected"] == r["budget"] and
                len(r["applicationScopes"]) == r["budget"] and r["recoveryScope"] is not None,
             "qualified": False} for r in runs]


def load_rows(path: Path) -> tuple[dict[str, int], list[Row]]:
    summary: dict[str, int] = {}
    rows: list[Row] = []
    with path.open(newline="", encoding="utf-8-sig") as stream:
        reader = csv.reader(stream)
        metadata = next(reader, [])
        keys = ("schema", "capture_epoch", "published", "dropped", "overwritten")
        if metadata[:2] == ["schema", "3"]:
            keys += ("lost_scopes", "filtered_events", "capacity_omitted_events", "full")
        if tuple(metadata[::2]) != keys or len(metadata) != 2 * len(keys):
            raise ValueError("missing FERF trace metadata")
        summary = {key: int(value) for key, value in zip(keys, metadata[1::2])}
        if summary["schema"] not in (2, 3) or summary["capture_epoch"] <= 0 or min(summary.values()) < 0:
            raise ValueError("unsupported FERF trace metadata")
        first = next(reader, [])
        expected = (
            "sequence,event_id,scope,parent_invocation,nesting,thread,site,enter,"
            "shape,geometry,morph_data,base,resource_arg,aux,count,flag,native_snapshot,"
            "indices,weights,generation,buffer,capture_epoch,node,dispatch_geometry,head_part"
        ).split(",")
        if summary["schema"] == 3:
            expected.extend(("snapshot_status", "scope_size"))
        if first != expected:
            raise ValueError("unexpected FERF trace header")
        for values in reader:
            if len(values) != len(first):
                raise ValueError(f"row width {len(values)} != {len(first)}")
            if values[7] not in ("0", "1") or values[16] not in ("0", "1"):
                raise ValueError("invalid trace boolean")
            rows.append(
                Row(
                    sequence=int(values[0]),
                    event_id=int(values[1]),
                    scope=int(values[2]),
                    parent_invocation=int(values[3]),
                    nesting=int(values[4]),
                    thread=int(values[5]),
                    site=int(values[6]),
                    enter=values[7] == "1",
                    shape=values[8],
                    geometry=values[9],
                    morph_data=values[10],
                    base=values[11],
                    resource_argument=values[12],
                    auxiliary=values[13],
                    count=int(values[14]),
                    flag=int(values[15]),
                    native_snapshot=values[16] == "1",
                    indices=values[17],
                    weights=values[18],
                    generation=values[19],
                    buffer=values[20],
                    capture_epoch=int(values[21]),
                    node=values[22],
                    dispatch_geometry=values[23],
                    head_part=int(values[24]),
                    snapshot_status=int(values[25]) if summary['schema'] == 3 else 0,
                    scope_size=int(values[26]) if summary['schema'] == 3 else 0,
                )
            )
    return summary, rows


def analyze(rows: list[Row], summary: dict[str, int]) -> dict:
    ordered = sorted(rows, key=lambda row: row.sequence)
    out_of_order = sum(
        1 for previous, current in zip(rows, ordered) if previous.sequence != current.sequence
    )
    site_counts = Counter(SITE_NAMES.get(row.site, f"Unknown({row.site})") for row in ordered)
    thread_counts = Counter(str(row.thread) for row in ordered)
    scopes: dict[int, list[Row]] = defaultdict(list)
    for row in ordered:
        scopes[row.scope].append(row)

    events: dict[int, list[Row]] = defaultdict(list)
    for row in ordered:
        events[row.event_id].append(row)

    epoch = summary.get("capture_epoch")
    published = summary.get("published", len(ordered))
    overwritten = summary.get("overwritten", 0)
    unbounded_loss = bool(
        summary.get("dropped", 0) or
        len(ordered) != published - overwritten or
        any(row.sequence != index for index, row in enumerate(ordered, overwritten + 1))
    )
    invalid_events = set()
    for event_id, pair in events.items():
        if len(pair) != 2:
            invalid_events.add(event_id)
            continue
        enter, exit = pair
        fields = ("thread", "site", "scope", "parent_invocation", "nesting", "capture_epoch", "head_part")
        if (
            not enter.enter or exit.enter or enter.sequence >= exit.sequence or
            any(getattr(enter, field) != getattr(exit, field) for field in fields) or
            enter.capture_epoch != epoch or enter.site not in SITE_NAMES or
            event_id <= 0 or enter.scope <= 0 or enter.thread <= 0
        ):
            invalid_events.add(event_id)

    overlapping_scopes = set()
    roots_by_thread = defaultdict(list)
    for scope, scope_rows in scopes.items():
        root_pair = events[scope]
        if scope not in invalid_events and len(root_pair) == 2 and root_pair[0] == scope_rows[0]:
            roots_by_thread[root_pair[0].thread].append((root_pair[0].sequence, root_pair[1].sequence, scope))
    for roots in roots_by_thread.values():
        latest_exit, latest_scope = 0, 0
        for enter, exit, scope in sorted(roots):
            if enter < latest_exit:
                overlapping_scopes.update((scope, latest_scope))
            if exit > latest_exit:
                latest_exit, latest_scope = exit, scope

    complete_scopes = 0
    incomplete_scopes = 0
    reset_without_batch = 0
    batch_without_reset = 0
    update_scopes = 0
    reset_batch_scopes = 0
    correlated_parts = 0
    unknown_parts = 0
    strict_witnesses = []
    resource_witnesses = []
    qualified_dispatches = []
    snapshot_statuses = Counter()
    previous_channels = {}
    omitted_channels = Counter()
    explicit_zero_transitions = Counter()
    reset_parts_without_batch = 0
    complete_scope_ids = set()
    for scope, scope_rows in scopes.items():
        root = scope_rows[0]
        valid = (
            not unbounded_loss and scope not in overlapping_scopes and root.enter and root.event_id == scope and
            root.nesting == 0 and root.parent_invocation == 0
        )
        stack = []
        for row in scope_rows:
            if row.event_id in invalid_events or row.thread != root.thread:
                valid = False
                break
            if row.enter:
                parent = stack[-1] if stack else 0
                if row.parent_invocation != parent or row.nesting != len(stack) or (
                    not stack and row.event_id != scope
                ):
                    valid = False
                    break
                stack.append(row.event_id)
            elif not stack or stack.pop() != row.event_id:
                valid = False
                break

        if summary.get("schema") == 3 and (
            root.sequence + len(scope_rows) - 1 != scope_rows[-1].sequence or
            any(row.scope_size != len(scope_rows) for row in scope_rows)
        ):
            valid = False
        if not valid or stack:
            incomplete_scopes += 1
            continue
        complete_scopes += 1
        complete_scope_ids.add(scope)
        if summary.get("schema") == 3:
            for row in scope_rows:
                if row.site not in (5, 6) or not row.enter:
                    continue
                snapshot_statuses[row.snapshot_status] += 1
                if not row.native_snapshot:
                    continue
                try:
                    indices = [int(value) for value in row.indices.split("|")]
                    weights = [float(value) for value in row.weights.split("|")]
                except ValueError:
                    continue
                if (
                    row.snapshot_status != 1 or len(weights) != len(indices) or len(indices) != row.count or
                    (row.site == 6 and row.count != 1) or not 1 <= row.count <= 54 or
                    len(set(indices)) != len(indices) or
                    any(not 0 <= index < 54 for index in indices) or
                    not all(math.isfinite(value) for value in weights)
                ):
                    continue
                qualified_dispatches.append({
                    "scope": scope, "event": row.event_id, "site": SITE_NAMES[row.site],
                    "geometry": row.dispatch_geometry, "morphData": row.morph_data,
                    "headPart": row.head_part,
                    "semantics": "filtered_batch" if row.site == 5 else "single_local",
                    "channels": dict(zip(indices, weights)),
                })
                if row.site == 5:
                    key = (row.thread, row.dispatch_geometry, row.morph_data)
                    current = dict(zip(indices, weights))
                    previous = previous_channels.get(key, {})
                    omitted_channels.update(previous.keys() - current.keys())
                    explicit_zero_transitions.update(
                        index for index, value in current.items()
                        if value == 0 and previous.get(index, 0) != 0
                    )
                    previous_channels[key] = current
        if root.site not in (7, 8):
            continue
        update_scopes += 1
        siblings = {
            row.site for row in scope_rows
            if row.enter and row.parent_invocation == root.event_id
        }
        parts = {}
        current_part = 0
        for row in scope_rows:
            if not row.enter or row.parent_invocation != root.event_id:
                continue
            if row.site == 9 and row.head_part == row.event_id:
                current_part = row.head_part
                parts[row.head_part] = (row.shape, set())
            elif row.site in (0, 1, 4):
                anchor = parts.get(row.head_part)
                if anchor is None or row.head_part != current_part or (row.site in (0, 1) and row.shape != anchor[0]):
                    unknown_parts += 1
                else:
                    anchor[1].add(row.site)
        correlated_parts += sum(bool(sites & {0, 1}) and 4 in sites for _, sites in parts.values())
        reset_parts_without_batch += sum(
            bool(sites & {0, 1}) and 4 not in sites for _, sites in parts.values()
        )
        children = defaultdict(list)
        for row in scope_rows:
            if row.enter:
                children[row.parent_invocation].append(row)
        for part, (shape, _) in parts.items():
            anchors = [
                row for row in children[root.event_id]
                if row.head_part == part and row.site in (0, 1, 4)
            ]
            if shape == "0" or len(anchors) != 2:
                continue
            reset_call, head_batch = anchors
            if (
                reset_call.site not in (0, 1) or reset_call.shape != shape or head_batch.site != 4 or
                events[part][1].sequence >= reset_call.sequence or root.node == "0" or head_batch.node != root.node
            ):
                continue
            commits = [row for row in children[reset_call.event_id] if row.site in (2, 3)]
            batches = [row for row in children[head_batch.event_id] if row.site == 5]
            if len(commits) != 1 or len(batches) != 1:
                continue
            commit, batch_call = commits[0], batches[0]
            if commit.head_part == batch_call.head_part == part and commit.geometry == batch_call.dispatch_geometry == shape:
                strict_witnesses.append({
                    "scope": scope, "thread": root.thread, "headPart": part, "geometry": shape,
                    "reset": reset_call.event_id, "commit": commit.event_id, "batch": batch_call.event_id,
                })
                resolver = events[part][1]
                evaluators = [row for row in children[batch_call.event_id] if row.site == 10]
                packed = {
                    SITE_NAMES[row.site]: {
                        "expected": int(events[row.event_id][1].shape),
                        "actual": int(events[row.event_id][1].geometry),
                        "count": row.count,
                    }
                    for row in children[commit.event_id]
                    if row.site in (11, 12, 13) and events[row.event_id][1].flag == 1
                }
                if resolver.morph_data == batch_call.morph_data != "0" and len(evaluators) == 1:
                    evaluator = evaluators[0]
                    if evaluator.dispatch_geometry == shape and evaluator.node != "3":
                        resource_witnesses.append({
                            "scope": scope, "part": part, "geometry": shape,
                            "morphData": resolver.morph_data, "recordCount": evaluator.count,
                            "hasEvaluatorAuxArray": evaluator.auxiliary != "0",
                            "evaluatorBackend": {"1": "VanillaNative", "2": "VerifiedCET"}.get(evaluator.node, "UNKNOWN"),
                            "numericalQualification": False,
                            "nonnullEvaluatorAuxSlots": int(evaluator.shape) if evaluator.flag == 1 else None,
                            "basisFirstVertex": packed,
                            "basisFirstVertexMatches": len(packed) == 3 and all(
                                axis["expected"] == axis["actual"] for axis in packed.values()
                            ),
                        })
        reset = bool(siblings & {0, 1})
        batch = 4 in siblings
        reset_batch_scopes += reset and batch
        reset_without_batch += reset and not batch
        batch_without_reset += batch and not reset

    witness_batches = {entry["batch"] for entry in strict_witnesses}
    topology_children = defaultdict(list)
    for row in ordered:
        if row.enter and row.site in (18, 19) and row.scope in complete_scope_ids:
            topology_children[row.parent_invocation].append(row)
    lifetime_children = defaultdict(list)
    for row in ordered:
        if row.enter and row.site in (15, 20, 21, 22) and row.scope in complete_scope_ids:
            lifetime_children[row.parent_invocation].append(row)
    lifetime_witnesses = []
    phase_names = {1: "RESOLVER_RETURN", 2: "DISPATCH_ENTRY", 3: "LOCKED_DECODE", 4: "DISPATCH_RETURN"}
    chain_status = {0: "NOT_ATTEMPTED", 1: "OBSERVED", 2: "LAYOUT_UNQUALIFIED",
                    3: "NO_CONTEXT", 4: "EXTRA_CONTAINER_UNAVAILABLE", 5: "EXTRA_NOT_UNIQUE",
                    6: "CHAIN_UNREADABLE", 7: "HOLDER_BUSY", 8: "MORPH_OR_REF_MISMATCH",
                    9: "METADATA_CHANGED"}
    fields = ("flag", "shape", "geometry", "base", "resource_argument", "auxiliary",
              "count", "node", "dispatch_geometry", "morph_data")
    for batch_id, siblings in lifetime_children.items():
        pair = events.get(batch_id, [])
        if len(pair) != 2 or pair[0].site != 5 or batch_id not in witness_batches:
            continue
        batch = pair[0]
        declaration = [r for r in siblings if r.site == 20]
        phases = [r for r in siblings if r.site == 21]
        binding = [r for r in siblings if r.site == 22]
        plans = [r for r in siblings if r.site == 15]
        if len(declaration) != 1 or len(phases) != 4 or len(binding) != 1 or len(plans) != 1:
            continue
        d, b, plan = declaration[0], binding[0], plans[0]
        if [r.flag >> 4 for r in phases] != [1, 2, 3, 4]:
            continue
        if not all(r.scope == batch.scope and r.head_part == batch.head_part != 0
                   and r.dispatch_geometry == batch.dispatch_geometry != "0"
                   for r in siblings):
            continue
        if not all(len(events[r.event_id]) == 2 and
                   all(getattr(r, name) == getattr(events[r.event_id][1], name) for name in fields)
                   for r in siblings):
            continue
        if not (d.morph_data == b.morph_data == plan.morph_data == batch.morph_data != "0" and
                d.sequence < phases[0].sequence < phases[1].sequence < phases[2].sequence <
                phases[3].sequence < b.sequence < plan.sequence and
                b.geometry == plan.geometry and b.node == plan.node and
                bool(b.flag & 128) == bool(plan.flag & 32)):
            continue
        chains = [{"phase": phase_names[r.flag >> 4],
                   "status": chain_status.get(r.flag & 15, "UNKNOWN"),
                   "extra": r.shape, "holder": r.geometry, "link": r.base,
                   "middle": r.resource_argument, "owner": r.auxiliary,
                   "morphData": r.morph_data, "nodeResource": r.node, "sampledRefCount": r.count}
                  for r in phases]
        chain_fields = ("shape", "geometry", "base", "resource_argument", "auxiliary", "node", "morph_data")
        exported_consistent = all((r.flag & 15) == 1 and r.morph_data == batch.morph_data and r.count > 0 and
                                  all(getattr(r, key) == getattr(phases[0], key) for key in chain_fields)
                                  for r in phases)
        lifetime_witnesses.append({
            "epoch": batch.capture_epoch, "scope": batch.scope, "headPart": batch.head_part,
            "batch": batch_id, "geometry": batch.dispatch_geometry, "morphData": batch.morph_data,
            "declaredNpc": d.shape, "declaredNpcFormId": int(d.base),
            "declaredHeadPart": d.geometry, "declaredHeadPartFormId": int(d.resource_argument),
            "declaredMorphSlots": int(d.auxiliary), "declaredMatches": d.count,
            "declarationScanComplete": bool(d.flag & 1),
            "actualHDPT": "UNKNOWN", "loadedResource": "UNKNOWN",
            "phases": chains, "exportedChainConsistent": exported_consistent,
            "runtimeChainConsistent": bool(b.flag & 1), "epochCurrent": bool(b.flag & 2),
            "recordAnchorConsistent": bool(b.flag & 4), "bindingStable": bool(b.flag & 8),
            "uniqueDeclaration": bool(b.flag & 16), "lockedSample": bool(b.flag & 32),
            "layoutVerified": bool(b.flag & 64), "candidate": bool(b.flag & 128),
            "lifecycleEpoch": int(b.base), "observationSerial": int(b.resource_argument),
            "stableUpdates": b.count, "table": b.shape, "record": b.geometry,
            "payload": b.auxiliary, "faceNode": b.node,
            "identityQualified": False, "ownershipQualified": False,
            "nativeGeneration": "UNKNOWN", "synchronizationQualified": False})
    for sample in qualified_dispatches:
        sample["strictUpdateWitness"] = sample["event"] in witness_batches

    shape_to_geometry: dict[str, set[str]] = defaultdict(set)
    geometry_to_shape: dict[str, set[str]] = defaultdict(set)
    duplicate_shapes: Counter[str] = Counter()
    duplicate_geometries: Counter[str] = Counter()
    for row in ordered:
        if row.site in (10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29):
            continue
        if row.shape != "0":
            duplicate_shapes[row.shape] += 1
            if row.geometry != "0":
                shape_to_geometry[row.shape].add(row.geometry)
        if row.geometry != "0":
            duplicate_geometries[row.geometry] += 1
            if row.shape != "0":
                geometry_to_shape[row.geometry].add(row.shape)

    def decode_chain(row: Row) -> bool:
        # Legacy 0.3.1 rows lack explicit target-domain metadata. Preserve
        # their original result without claiming the new scoped association.
        if row.shape == "0" and row.dispatch_geometry == "0" and row.flag in (1, 2):
            return True
        evaluator = events[row.parent_invocation][0]
        batch_pair = events.get(evaluator.parent_invocation, [])
        if len(batch_pair) != 2 or batch_pair[0].event_id not in witness_batches:
            return False
        batch = batch_pair[0]
        return (
            batch.site == 5 and batch.head_part == row.head_part and
            evaluator.dispatch_geometry == batch.dispatch_geometry == row.dispatch_geometry == row.shape != "0" and
            batch.morph_data == row.morph_data != "0" and int(row.geometry) == 7
        )

    numeric_children = defaultdict(list)
    for row in ordered:
        if row.enter and row.site in (23, 24) and row.scope in complete_scope_ids:
            numeric_children[row.parent_invocation].append(row)
    numeric_witnesses = []
    numeric_status = {0: "NOT_ATTEMPTED", 1: "EXACT", 2: "DECODE_MISMATCH",
                      3: "UNSUPPORTED_RECORD", 4: "UNREADABLE", 5: "CONTEXT_CHANGED",
                      6: "REPEATED", 7: "MALFORMED_OR_ARITHMETIC", 8: "FLOAT_MISMATCH",
                      9: "PACKED_MISMATCH", 10: "PREPARED", 11: "SUBSTITUTED_EXACT"}
    numeric_summary_children = defaultdict(list)
    for row in ordered:
        if row.enter and row.site == 25 and row.scope in complete_scope_ids:
            numeric_summary_children[row.parent_invocation].append(row)
    summary_by_batch = {}
    proxy_statuses = {0: "NOT_ATTEMPTED", 1: "SKIPPED_OMITTED", 2: "SKIPPED_ZERO",
                      3: "PREPARED", 4: "FAILED", 5: "POSITIVE_NO_PLAN"}
    for batch_id, summaries in numeric_summary_children.items():
        pair = events.get(batch_id, [])
        plans = [r for r in lifetime_children[batch_id] if r.site == 15]
        if len(pair) != 2 or pair[0].site != 5 or len(summaries) != 1 or len(plans) != 1:
            continue
        batch, r, plan = pair[0], summaries[0], plans[0]
        if not (r.scope == batch.scope == plan.scope and r.head_part == batch.head_part == plan.head_part != 0 and
                r.dispatch_geometry == batch.dispatch_geometry == plan.dispatch_geometry != "0" and
                r.morph_data == batch.morph_data == plan.morph_data != "0" and
                r.geometry == plan.geometry and r.node == plan.node and r.sequence < plan.sequence and
                len(events[r.event_id]) == 2 and
                all(getattr(r, name) == getattr(events[r.event_id][1], name) for name in fields) and
                int(r.shape) == int(plan.auxiliary) >> 32):
            continue
        proxy_status, source = r.flag & 0x7F, int(r.shape)
        prepare, floating, packed = int(r.base), int(r.resource_argument) >> 8, int(r.resource_argument) & 0xFF
        commits, proxy_error = int(r.auxiliary) >> 32, int(r.auxiliary) & 0xFFFFFFFF
        reported_exact = bool(r.flag & 0x80)
        if (proxy_status not in proxy_statuses or source not in (0, 1, 2) or
            (proxy_status == 1 and source != 0) or (proxy_status == 2 and source != 1) or
            (proxy_status in (3, 4, 5) and source != 2) or
            (proxy_status == 4) != bool(proxy_error) or
            (reported_exact and not (prepare == 10 and floating == packed == 1 and commits == 1 and r.count > 0)) or
            (plan.flag & 32 and not (reported_exact and proxy_status == 3))):
            continue
        summary_by_batch[batch_id] = {
            "epoch": batch.capture_epoch, "scope": batch.scope, "headPart": batch.head_part,
            "batch": batch_id, "geometry": batch.dispatch_geometry, "sourceState": source,
            "nativeAttempted": prepare != 0, "nativePrepareStatus": numeric_status.get(prepare, "UNKNOWN"),
            "floatStatus": numeric_status.get(floating, "UNKNOWN"), "packedStatus": numeric_status.get(packed, "UNKNOWN"),
            "nativeExactReported": reported_exact, "commits": commits, "components": r.count,
            "proxyShadowStatus": proxy_statuses[proxy_status],
            "proxyError": numeric_status.get(proxy_error, "UNKNOWN") if proxy_error else None,
            "candidateReported": bool(plan.flag & 32), "proxyExecuted": False, "qualified": False}
    for evaluator_id, samples in numeric_children.items():
        pair = events.get(evaluator_id, [])
        if len(pair) != 2 or pair[0].site != 10 or pair[0].node not in ("1", "2"):
            continue
        evaluator = pair[0]
        batch_pair = events.get(evaluator.parent_invocation, [])
        if len(batch_pair) != 2 or batch_pair[0].site != 5 or batch_pair[0].event_id not in witness_batches:
            continue
        batch = batch_pair[0]
        if len(samples) != 2 or [r.site for r in samples] != [23, 24]:
            continue
        a, b = samples
        if not all(r.scope == batch.scope and r.head_part == batch.head_part != 0 and
                   r.dispatch_geometry == batch.dispatch_geometry == evaluator.dispatch_geometry != "0" and
                   r.morph_data == batch.morph_data != "0" and
                   len(events[r.event_id]) == 2 and
                   all(getattr(r, name) == getattr(events[r.event_id][1], name) for name in fields)
                   for r in samples):
            continue
        if not (a.sequence < b.sequence and a.node == b.node and a.count == b.count):
            continue
        decode = [r for r in ordered if r.site == 14 and r.enter and r.parent_invocation == evaluator_id
                  and r.scope == batch.scope and r.flag == 1 and decode_chain(r)]
        exact = (len(decode) == 1 and events[decode[0].event_id][1].sequence < a.sequence and
                 a.count == decode[0].count * 3 and a.count > 0 and a.flag == b.flag == 1 and
                 a.shape == b.shape == "0" and a.base == a.auxiliary and b.base == b.auxiliary)
        summary_record = summary_by_batch.get(batch.event_id)
        summary_present = batch.event_id in numeric_summary_children
        shadow_status = summary_record["proxyShadowStatus"] if summary_record else "UNKNOWN"
        summary_consistent = (summary_record is not None and
            summary_record["nativeExactReported"] == exact and summary_record["commits"] == 1 and
            summary_record["components"] == a.count and
            summary_record["floatStatus"] == numeric_status.get(a.flag, "UNKNOWN") and
            summary_record["packedStatus"] == numeric_status.get(b.flag, "UNKNOWN") and
            (shadow_status == "PREPARED" or a.resource_argument == b.resource_argument == "0"))
        numeric_witnesses.append({
            "epoch": batch.capture_epoch, "scope": batch.scope, "headPart": batch.head_part,
            "batch": batch.event_id, "evaluator": evaluator_id, "geometry": batch.dispatch_geometry,
            "morphData": batch.morph_data, "components": a.count, "backend": evaluator.node,
            "floatStatus": numeric_status.get(a.flag, "UNKNOWN"), "packedStatus": numeric_status.get(b.flag, "UNKNOWN"),
            "floatMismatchCount": int(a.shape), "packedMismatchCount": int(b.shape),
            "nativeFloatExpectedHash": a.base, "nativeFloatActualHash": a.auxiliary,
            "hypotheticalMergedFloatHash": a.resource_argument if not summary_present or shadow_status == "PREPARED" else None,
            "nativePackedExpectedHash": b.base, "nativePackedActualHash": b.auxiliary,
            "hypotheticalMergedPackedHash": b.resource_argument if not summary_present or shadow_status == "PREPARED" else None,
            "proxyShadowStatus": shadow_status, "numericSummaryConsistent": summary_consistent if summary_present else None,
            "nativeNumericExact": exact, "proxyExecuted": b.flag == 11, "ownershipQualified": False,
            "synchronizationQualified": False, "qualified": False})
    owned_children = defaultdict(list)
    for row in ordered:
        if row.enter and row.site == 26 and row.scope in complete_scope_ids:
            owned_children[row.parent_invocation].append(row)
    numeric_by_batch = defaultdict(list)
    for witness in numeric_witnesses:
        numeric_by_batch[witness["batch"]].append(witness)
    owned_status = {0: "NOT_ATTEMPTED", 1: "EXACT", 2: "INVALID_CONTEXT",
                    3: "LOCK_MISMATCH", 4: "INVALID_DOMAIN", 5: "ARITHMETIC_FAILED",
                    6: "FLOAT_MISMATCH", 7: "PACKED_MISMATCH", 8: "CONTEXT_CHANGED",
                    9: "NATIVE_MISMATCH", 10: "PREPARED"}
    owned_witnesses = []
    for batch_id, samples in owned_children.items():
        pair = events.get(batch_id, [])
        plans = [r for r in lifetime_children[batch_id] if r.site == 15]
        if (len(pair) != 2 or pair[0].site != 5 or batch_id not in witness_batches or
                len(samples) != 1 or len(plans) != 1):
            continue
        batch, r, plan = pair[0], samples[0], plans[0]
        summary_record = summary_by_batch.get(batch_id)
        if (summary_record is None or r.scope != batch.scope or r.scope != plan.scope or
                r.head_part != batch.head_part or r.head_part != plan.head_part or not r.head_part or
                r.thread != batch.thread or r.dispatch_geometry != batch.dispatch_geometry or
                r.dispatch_geometry != plan.dispatch_geometry or r.dispatch_geometry == "0" or
                r.morph_data != batch.morph_data or r.morph_data != plan.morph_data or r.morph_data == "0" or
                r.sequence >= plan.sequence or len(events[r.event_id]) != 2 or
                not all(getattr(r, key) == getattr(events[r.event_id][1], key) for key in fields) or
                r.count != summary_record["components"]):
            continue
        status = r.flag & 0x3F
        ready_reported = bool(r.flag & 0x80)
        owner = int(r.shape)
        before, after = int(r.node) >> 32, int(r.node) & 0xFFFFFFFF
        changed_float, changed_packed = int(r.auxiliary) & 0xFFFFFFFF, int(r.auxiliary) >> 32
        if status not in owned_status or changed_float > r.count or changed_packed > changed_float:
            continue
        nums = numeric_by_batch[batch_id]
        num = nums[0] if len(nums) == 1 else None
        actual_pair = numeric_children[num["evaluator"]] if num else []
        matching_numeric = bool(num and num["numericSummaryConsistent"] and num["nativeNumericExact"] and
            num["proxyShadowStatus"] == "PREPARED" and num["components"] == r.count and
            len(actual_pair) == 2 and actual_pair[0].geometry == r.geometry != "0" and
            events[actual_pair[1].event_id][1].sequence < r.sequence and
            num["hypotheticalMergedFloatHash"] == r.base and
            num["hypotheticalMergedPackedHash"] == r.resource_argument)
        exact = status == 1 and matching_numeric and owner == r.thread and before == after and before > 0
        ready = exact and ready_reported and summary_record["candidateReported"]
        owned_witnesses.append({
            "epoch": batch.capture_epoch, "scope": batch.scope, "batch": batch_id,
            "headPart": batch.head_part, "geometry": batch.dispatch_geometry, "morphData": batch.morph_data,
            "status": owned_status[status], "commitRoute": ("FEATURE" if r.flag & 0x40 else "NORMAL") if status else "UNKNOWN",
            "components": r.count, "changedFloatComponents": changed_float, "changedPackedComponents": changed_packed,
            "lockOwner": owner, "thread": r.thread, "lockDepthBefore": before, "lockDepthAfter": after,
            "ownedFloatHash": r.base if status == 1 else None, "ownedPackedHash": r.resource_argument if status == 1 else None,
            "ownedExact": exact, "readyReported": ready_reported, "ownedReady": ready,
            "proxyExecuted": False, "qualified": False, "ownershipQualified": False, "synchronizationQualified": False})
    control_children = defaultdict(list)
    for row in ordered:
        if row.enter and row.site == 27 and row.scope in complete_scope_ids:
            control_children[row.parent_invocation].append(row)
    control_status = {0: "NONE", 1: "INELIGIBLE", 2: "WARMUP", 3: "BUDGET_USED",
                      4: "SELECTED", 5: "APPLIED_EXACT", 6: "FAILED",
                      7: "RECOVERY_EXACT", 8: "RECOVERY_FAILED"}
    admission_children = defaultdict(list)
    for row in ordered:
        if row.enter and row.site == 28 and row.scope in complete_scope_ids:
            admission_children[row.parent_invocation].append(row)
    gate_names = ['NONE','DISABLED','STICKY_DISABLED','ALREADY_SUBSTITUTED','TARGET','DECLARATION',
                  'RESET','NATIVE_PREFIX','PLAN','NUMERIC','ROUTE','NO_PACKED_CHANGE','TOPOLOGY',
                  'WEIGHT','DOMAIN','BACKEND','CHAIN','ANCHOR','LOCK','CURRENT_CHAIN','CURRENT_ANCHOR',
                  'CURRENT_TOPOLOGY','BINDING_BUSY','BUDGET_USED','PRIOR_BINDING','FINAL_CHECK',
                  'SESSION_REJECTED','ADMITTED']
    admission_witnesses = []
    controlled_witnesses = []
    for batch_id, samples in control_children.items():
        pair = events.get(batch_id, [])
        plans = [r for r in lifetime_children[batch_id] if r.site == 15]
        if (len(pair) != 2 or pair[0].site != 5 or batch_id not in witness_batches or
                len(samples) != 1 or len(plans) != 1):
            continue
        batch, r, plan = pair[0], samples[0], plans[0]
        summary_record = summary_by_batch.get(batch_id)
        if (summary_record is None or r.scope != batch.scope or r.scope != plan.scope or
                r.head_part != batch.head_part or r.head_part != plan.head_part or not r.head_part or
                r.thread != batch.thread or r.dispatch_geometry != batch.dispatch_geometry or
                r.dispatch_geometry != plan.dispatch_geometry or r.dispatch_geometry == "0" or
                r.morph_data != batch.morph_data or r.morph_data != plan.morph_data or r.morph_data == "0" or
                r.node != plan.node or r.sequence >= plan.sequence or len(events[r.event_id]) != 2 or
                not all(getattr(r, key) == getattr(events[r.event_id][1], key) for key in fields) or
                r.count != summary_record["components"] or int(r.auxiliary) != (int(plan.auxiliary) & 0xFFFFFFFF)):
            continue
        status, substituted = r.flag & 0x7F, bool(r.flag & 0x80)
        if (status not in control_status or (status in (4, 5, 6)) != substituted or
                int(r.shape) > r.count):
            continue
        nums = numeric_by_batch[batch_id]
        num = nums[0] if len(nums) == 1 else None
        actual_pair = numeric_children[num["evaluator"]] if num else []
        associated = bool(num and num["numericSummaryConsistent"] and len(actual_pair) == 2 and
                          actual_pair[0].geometry == r.geometry != "0" and
                          events[actual_pair[1].event_id][1].sequence < r.sequence)
        owners = owned_children[batch_id]
        o = owners[0] if len(owners) == 1 else None
        lock_ok = bool(o and len(events[o.event_id]) == 2 and
            all(getattr(o, key) == getattr(events[o.event_id][1], key) for key in fields) and
            o.scope == r.scope and o.thread == r.thread and o.head_part == r.head_part and
            o.geometry == r.geometry and o.dispatch_geometry == r.dispatch_geometry and o.morph_data == r.morph_data and
            o.count == r.count and (o.flag & 0x3F) == 1 and bool(o.flag & 0x40) and
            int(o.shape) == r.thread and int(o.node) >> 32 == (int(o.node) & 0xFFFFFFFF) == 1 and
            (int(o.auxiliary) >> 32) > 0 and o.resource_argument == r.base)
        weight = struct.unpack("<f", struct.pack("<I", int(r.auxiliary)))[0]
        # Legacy R8 captures have no site28; preserve their analysis.
        admission_present = bool(admission_children)
        admission_ok = False
        admitted = False
        raw_bits = None
        effective_bits = int(r.auxiliary)
        gain_limit = struct.unpack('<f', struct.pack('<I', 0x3D4CCCCD))[0]
        persistent = False
        gate = "LEGACY_UNKNOWN"
        aa = admission_children.get(batch_id, [])
        if len(aa) == 1:
            a = aa[0]
            gate_id = int(a.shape)
            raw_bits = int(a.base)
            scaled = a.flag in (1, 2)
            persistent = a.flag == 2
            if (len(events[a.event_id]) == 2 and
                    all(getattr(a, key) == getattr(events[a.event_id][1], key) for key in fields) and
                    a.scope == r.scope and a.thread == r.thread and a.head_part == r.head_part and
                    a.geometry == r.geometry and a.morph_data == r.morph_data and
                    a.dispatch_geometry == r.dispatch_geometry and a.node == r.node and a.count == r.count and
                    r.sequence < a.sequence < plan.sequence and a.flag in (0, 1, 2) and
                    0 <= gate_id < len(gate_names) and int(a.resource_argument) == effective_bits and
                    controlled_weight_evidence(raw_bits, effective_bits, int(a.auxiliary), scaled, persistent)):
                gate = gate_names[gate_id]
                gain_limit = struct.unpack('<f', struct.pack('<I', int(a.auxiliary)))[0]
                admission_ok = True
                if scaled:
                    try:
                        indices = [int(v) for v in batch.indices.split("|")] if batch.indices else []
                        weights = [float(v) for v in batch.weights.split("|")] if batch.weights else []
                        positions = [i for i, v in enumerate(indices) if v == 41]
                        observed = (struct.unpack("<I", struct.pack("<f", weights[positions[0]]))[0]
                                    if len(positions) == 1 else 0)
                        admission_ok = (batch.native_snapshot and len(indices) == len(weights) and
                                        len(positions) <= 1 and observed == raw_bits)
                    except (ValueError, OverflowError, IndexError, struct.error):
                        admission_ok = False
                admitted = admission_ok and scaled and gate == "ADMITTED"
                admission_witnesses.append({
                    "batch": batch_id, "epoch": batch.capture_epoch, "gate": gate, "scaled": scaled,
                    "rawWeightBits": raw_bits, "effectiveWeightBits": effective_bits,
                    "gainBits": int(a.auxiliary), "persistent": persistent, "weightEvidenceConsistent": admission_ok,
                    "admittedReported": gate == "ADMITTED"})
        applied_exact = bool(status == 5 and substituted and associated and lock_ok and
            0.0 < weight <= gain_limit and
            (not admission_present or admitted) and summary_record["sourceState"] == 2 and
            num["floatStatus"] == "EXACT" and num["floatMismatchCount"] == 0 and
            num["nativeFloatExpectedHash"] == num["nativeFloatActualHash"] and
            num["packedStatus"] == "SUBSTITUTED_EXACT" and summary_record["proxyShadowStatus"] == "PREPARED" and
            not summary_record["candidateReported"] and int(r.shape) == 0 and
            r.base == r.resource_argument == num["nativePackedActualHash"] == num["hypotheticalMergedPackedHash"] and
            r.base != num["nativePackedExpectedHash"] and r.count > 0)
        recovered = bool(status == 7 and not substituted and associated and num["nativeNumericExact"] and
                         r.base == r.resource_argument == "0")
        controlled_witnesses.append({
            "epoch": batch.capture_epoch, "scope": batch.scope, "batch": batch_id,
            "headPart": batch.head_part, "geometry": batch.dispatch_geometry, "morphData": batch.morph_data,
            "status": control_status[status], "substitutedReported": substituted,
            "components": r.count, "weightBits": int(r.auxiliary),
            "rawWeightBits": raw_bits, "admissionGate": gate, "persistent": persistent,
            "admissionEvidenceConsistent": admission_ok if admission_present else None,
            "expectedPackedHash": r.base if substituted else None,
            "actualPackedHash": r.resource_argument if substituted else None,
            "appliedMismatchCount": int(r.shape), "appliedExact": applied_exact,
            "recoveryExact": recovered, "qualified": False})
    session_children = defaultdict(list)
    for row in ordered:
        if row.enter and row.site == 29 and row.scope in complete_scope_ids:
            session_children[row.parent_invocation].append(row)
    sessions = []
    persistent_sessions = []
    for cw in controlled_witnesses:
        batch_id = cw["batch"]
        ss = session_children.get(batch_id, [])
        cc = control_children[batch_id]
        plans = [r for r in lifetime_children[batch_id] if r.site == 15]
        bindings = [r for r in lifetime_children[batch_id] if r.site == 22]
        if len(ss) != 1 or len(cc) != 1 or len(plans) != 1 or len(bindings) != 1:
            continue
        s, r, p, b = ss[0], cc[0], plans[0], bindings[0]
        persistent = bool(s.flag & 0x20)
        limit = 0xFFFFFFFF if persistent else 16
        state = s.flag & 0x1F if persistent else s.flag & 0x3F
        if (len(events[s.event_id]) != 2 or not all(getattr(s,k) == getattr(events[s.event_id][1],k) for k in fields) or
            s.scope != r.scope or s.thread != r.thread or s.head_part != r.head_part or
            s.geometry != r.geometry or s.morph_data != r.morph_data or s.node != r.node or
            s.dispatch_geometry != r.dispatch_geometry or not r.sequence < s.sequence < p.sequence or
            s.base != b.base or s.resource_argument != b.resource_argument or
            not s.flag & 0x40 or not s.flag & 0x80 or s.count != (0 if persistent else 16) or
            persistent != cw['persistent'] or not 0 <= int(s.auxiliary) <= int(s.shape) <= limit or state > 5):
            continue
        destination = persistent_sessions if persistent else sessions
        destination.append({"epoch": cw["epoch"], "scope": cw["scope"], "batch": batch_id,
            "lifecycleEpoch": int(s.base), "bindingSerial": int(s.resource_argument),
            "thread": s.thread, "node": s.node, "geometry": s.dispatch_geometry, "morphData": s.morph_data,
            "selected": int(s.shape), "passed": int(s.auxiliary), "budget": s.count, "state": state,
            "weightBits": cw["weightBits"], "appliedExact": cw["appliedExact"], "recoveryExact": cw["recoveryExact"]})
    target_scopes = list(dict.fromkeys(r.scope for r in ordered if r.enter and r.site == 16 and r.flag == 1
                                       and r.scope in complete_scope_ids))
    continuous_runs = summarize_continuous(sessions, target_scopes)
    reentrant_rows = sum(1 for row in ordered if row.nesting > 0)
    unknown_rows = sum(
        1 for row in ordered if "UNKNOWN" in (row.generation, row.buffer)
    )
    return {
        "summary": summary,
        "rows": len(ordered),
        "siteCounts": dict(sorted(site_counts.items())),
        "threads": dict(sorted(thread_counts.items())),
        "completeScopes": complete_scopes,
        "incompleteScopes": incomplete_scopes,
        "incompleteEventIds": sorted(invalid_events),
        "captureLoss": unbounded_loss or bool(overwritten) or bool(summary.get("lost_scopes", 0)),
        "strictWitnesses": strict_witnesses,
        "resourceWitnesses": resource_witnesses,
        "targetUpdateWitnesses": [
            {"epoch": row.capture_epoch, "scope": row.scope, "nativeNode": row.node,
             "queriedFaceNode": row.shape, "formToken": row.geometry,
             "requestedActor": row.count, "resolvedActor": int(row.base) >> 32,
             "race": int(row.base) & 0xFFFFFFFF,
             "selection": {1: "NODE_MATCH", 2: "FORM_NOT_FOUND", 3: "NOT_ACTOR_REFERENCE",
                           4: "FACE_NODE_NULL", 5: "NODE_MISMATCH"}.get(row.flag, "UNKNOWN"),
             "actualHDPT": "UNKNOWN"}
            for row in ordered if row.site == 16 and row.enter and row.scope in complete_scope_ids
            and len(events[row.parent_invocation]) == 2
            and events[row.parent_invocation][0].site in (7, 8)
            and events[row.parent_invocation][0].node == row.node
        ],
        "targetPartWitnesses": [
            {"epoch": row.capture_epoch, "scope": row.scope, "headPart": row.head_part,
             "nativeNode": row.node, "shape": row.shape, "vertexCount": row.count,
             "morphData": row.morph_data,
             "shapeName": struct.pack("<QQQ", int(row.base), int(row.resource_argument),
                                      int(row.auxiliary)).split(bytes(1), 1)[0].decode("utf-8", errors="replace"),
             "nodeMatch": bool(row.flag & 1), "nameMatch": bool(row.flag & 2),
             "domainMatch": bool(row.flag & 4), "nameTruncated": bool(row.flag & 8),
             "ambiguous": bool(row.flag & 16), "shapeNull": bool(row.flag & 32),
             "nameNull": bool(row.flag & 64), "actualHDPT": "UNKNOWN"}
            for row in ordered if row.site == 17 and row.enter and row.scope in complete_scope_ids
            and len(events[row.parent_invocation]) == 2
            and events[row.parent_invocation][0].site == 9
            and events[row.parent_invocation][0].head_part == row.head_part != 0
            and events[row.parent_invocation][0].shape == row.shape
            and events[row.parent_invocation][1].morph_data == row.morph_data
        ],
        "retargetDecodeAttempts": [
            {"epoch": row.capture_epoch, "scope": row.scope, "headPart": row.head_part,
             "parentInvocation": row.parent_invocation, "geometry": events[row.parent_invocation][0].dispatch_geometry,
             "basisShape": row.shape, "source": row.base, "count": row.count,
             "stride": row.resource_argument, "basisMask": int(row.geometry),
             "nodeMatch": bool(int(row.auxiliary) & 1), "shapeSelected": bool(int(row.auxiliary) & 2),
             "status": {0: "LEGACY_UNAVAILABLE", 1: "MATCH", 2: "LEGACY_MISMATCH",
                        3: "NO_UPDATE_CONTEXT", 4: "NO_DOMAIN_CANDIDATE", 5: "RESET_UNAVAILABLE",
                        6: "COMMIT_UNAVAILABLE", 7: "BASIS_INCOMPLETE", 8: "DISPATCH_MISMATCH",
                        9: "EVALUATOR_UNAVAILABLE_OR_REPEATED", 10: "BACKEND_MISMATCH",
                        11: "BUFFER_MISMATCH", 12: "DOMAIN_MISMATCH", 13: "STRIDE_MISMATCH",
                        14: "NUMERIC_MISMATCH"}.get(row.flag, "UNKNOWN"),
             "identityQualified": False}
            for row in ordered if row.site == 14 and row.enter and row.scope in complete_scope_ids
            and len(events[row.parent_invocation]) == 2
            and events[row.parent_invocation][0].site == 10
            and events[row.parent_invocation][0].head_part == row.head_part != 0
            and events[row.parent_invocation][0].node in ("1", "2")
        ],
        "retargetDecodeWitnesses": [
            {"epoch": row.capture_epoch, "scope": row.scope, "headPart": row.head_part,
             "parentInvocation": row.parent_invocation, "count": row.count,
             "stride": row.resource_argument,
             "basis": "MATCH" if row.flag == 1 else "MISMATCH",
             "geometry": row.dispatch_geometry, "source": row.base,
             "explicitScopedDomain": row.shape != "0",
             "identityQualified": False}
            for row in ordered if row.site == 14 and row.enter and row.flag in (1, 2, 11, 12, 13, 14)
            and row.scope in complete_scope_ids and len(events[row.parent_invocation]) == 2
            and events[row.parent_invocation][0].site == 10
            and events[row.parent_invocation][0].head_part == row.head_part != 0
            and events[row.parent_invocation][0].node in ("1", "2") and decode_chain(row)
        ],
        "topologyWitnesses": [
            {"epoch": row.capture_epoch, "scope": row.scope, "headPart": row.head_part,
             "batch": row.parent_invocation, "geometry": row.dispatch_geometry,
             "morphData": row.morph_data, "renderer": row.shape, "indexBuffer": row.geometry,
             "cpuData": row.base, "vertices": int(row.node), "triangles": row.count,
             "dataSize": int(row.resource_argument) >> 32, "maxDataSize": int(row.resource_argument) & 0xFFFFFFFF,
             "dataOffset": int(row.auxiliary) >> 32, "invalidCpuData": bool(int(row.auxiliary) & 1),
             "heapAllocated": bool(int(row.auxiliary) & 2), "pendingCopy": bool(int(row.auxiliary) & 4),
             "pendingRequests": bool(int(row.auxiliary) & 8),
             "ogCpuIndexLayoutVerified": bool(int(row.auxiliary) & 16),
             "gpuBufferPresent": bool(int(row.auxiliary) & 32),
             "status": {0:"NOT_ATTEMPTED",1:"EXACT",2:"ORIENTED_MULTISET",3:"UNORIENTED_MULTISET",
                        4:"CONNECTIVITY_DIFFERENT",5:"INVALID_INDEX",6:"DOMAIN_MISMATCH",
                        7:"NO_RENDERER",8:"NO_INDEX_BUFFER",9:"NO_CPU_DATA",10:"INVALID_CPU_DATA",
                        11:"PENDING_COPY",12:"OFFSET_UNQUALIFIED",13:"INVALID_SIZE",
                        14:"UNREADABLE",15:"METADATA_CHANGED",16:"LIMIT"}.get(row.flag,"UNKNOWN"),
             "expectedHash": comp.base, "actualHash": comp.auxiliary,
             "expectedTriangles": comp.count, "indexWidth": int(comp.resource_argument),
             "firstMismatch": None if int(comp.node) == 0xFFFFFFFF else int(comp.node),
             "expectedIndex": int(comp.shape), "actualIndex": int(comp.geometry),
             "orderedMatch": row.flag == 1 and comp.base == comp.auxiliary and row.count == comp.count
                             and int(comp.resource_argument) in (2, 4) and int(comp.node) == 0xFFFFFFFF,
             "identityQualified": False}
            for row in ordered if row.site == 18 and row.enter and row.scope in complete_scope_ids
            and len(events[row.parent_invocation]) == 2 and events[row.parent_invocation][0].site == 5
            and events[row.parent_invocation][0].head_part == row.head_part != 0
            and events[row.parent_invocation][0].dispatch_geometry == row.dispatch_geometry != "0"
            and events[row.parent_invocation][0].morph_data == row.morph_data != "0"
            for comps in [[c for c in topology_children[row.parent_invocation] if c.site == 19]]
            if len(comps) == 1 and sum(c.site == 18 for c in topology_children[row.parent_invocation]) == 1
            for comp in comps if comp.enter and comp.scope == row.scope and comp.head_part == row.head_part
            and comp.dispatch_geometry == row.dispatch_geometry and comp.morph_data == row.morph_data
            and comp.flag == row.flag and events[row.event_id][1].sequence < comp.sequence
            and all(getattr(events[row.event_id][1], field) == getattr(row, field)
                    and getattr(events[comp.event_id][1], field) == getattr(comp, field)
                    for field in ("flag", "shape", "geometry", "base", "resource_argument", "auxiliary", "count", "node", "dispatch_geometry", "morph_data"))
        ],
        "lifetimeWitnesses": lifetime_witnesses,
        "numericWitnesses": numeric_witnesses,
        "numericSummaryWitnesses": list(summary_by_batch.values()),
        "ownedCommitWitnesses": owned_witnesses,
        "controlledCommitWitnesses": controlled_witnesses,
        "controlledAdmissionWitnesses": admission_witnesses,
        "continuousSessionWitnesses": sessions,
        "persistentSessionWitnesses": persistent_sessions,
        "continuousRuns": continuous_runs,
        "retargetPlanWitnesses": [
            {"epoch": row.capture_epoch, "scope": row.scope, "headPart": row.head_part,
             "faceNode": row.node, "shape": row.shape, "geometry": row.dispatch_geometry,
             "morphData": row.morph_data, "record": row.geometry, "generation": "UNKNOWN",
             "loadedResource": "UNKNOWN", "actualHDPT": "UNKNOWN",
             "actor": int(row.base) >> 32, "race": int(row.base) & 0xFFFFFFFF,
             "inputState": int(row.auxiliary) >> 32,
             "weight": struct.unpack("<f", struct.pack("<I", int(row.auxiliary) & 0xFFFFFFFF))[0],
             "nativeCount": row.count, "evaluatorEntries": int(row.resource_argument) & 0xFFFFFFFF,
             "decodeBasis": {1: "MATCH", 2: "MISMATCH"}.get(int(row.resource_argument) >> 32, "UNKNOWN"),
             "plannedCount": row.count + 1 if row.flag & 32 else None,
             "failedGates": [name for bit, name in ((1, "topology"), (2, "bindingStability"),
                 (64, "backend"), (128, "commit")) if not row.flag & bit] +
                 [name for bit, name in ((4, "nativePrefix"), (8, "auxiliary"))
                  if not row.flag & (bit | 16)] + (["record"] if row.geometry == "0" else []),
             "zeroNative": bool(row.flag & 16), "candidate": bool(row.flag & 32),
             "qualified": False}
            for row in ordered if row.site == 15 and row.enter and row.scope in complete_scope_ids
            and len(events[row.parent_invocation]) == 2 and events[row.parent_invocation][0].site == 5
            and events[row.parent_invocation][0].head_part == row.head_part != 0
        ],
        "qualifiedDispatchSamples": qualified_dispatches,
        "snapshotStatusCounts": dict(sorted(snapshot_statuses.items())),
        "tokenLocalOmittedChannels": dict(sorted(omitted_channels.items())),
        "tokenLocalExplicitZeroTransitions": dict(sorted(explicit_zero_transitions.items())),
        "resetPartsWithoutBatch": reset_parts_without_batch,
        "nativeUpdateScopes": update_scopes,
        "resetBatchScopes": reset_batch_scopes,
        "correlatedHeadParts": correlated_parts,
        "unknownHeadPartCalls": unknown_parts,
        "resetWithoutBatch": reset_without_batch,
        "batchWithoutReset": batch_without_reset,
        "shapeToGeometry": {key: sorted(value) for key, value in shape_to_geometry.items()},
        "geometryToShape": {key: sorted(value) for key, value in geometry_to_shape.items()},
        "duplicateShapeTokens": {
            key: value for key, value in duplicate_shapes.items() if value > 1
        },
        "duplicateGeometryTokens": {
            key: value for key, value in duplicate_geometries.items() if value > 1
        },
        "reentrantRows": reentrant_rows,
        "unknownIdentityRows": unknown_rows,
        "outOfOrderRows": out_of_order,
    }


def verify_batch_witness(b):
    import struct
    import math

    def bits(x):
        return struct.unpack("<I", struct.pack("<f", x))[0]

    def require(test):
        if not test:
            raise ValueError("invalid strict batch witness")

    require(b["profile"] == "Shinano-R12-v1")
    require(len(b["inputs"]) == 54 and 0 <= b["present"] < 2**54)
    values = [struct.unpack("<f", struct.pack("<I", i))[0] for i in b["inputs"]]
    require(all(math.isfinite(v) and 0 <= v <= 1 for v in values))
    require(all(not v or b["present"] & (1 << i) for i, v in enumerate(values)))
    require(sum(1 << i for i, v in enumerate(values) if v > 0) == b["positive"])
    x, y = values[41], values[18]
    weights = [bits(max(0., (x + .5*y)*.25)), bits(max(0., (y + .5*x)*.25))]
    require(weights == b["weights"])
    mask = sum(1 << i for i, w in enumerate(weights) if w)
    require(mask == b["active"] and mask.bit_count() == b["count"])
    require(b["status"] in (1, 2, 3) and b["reason"] == "none" and b["route"] == 2)
    require(all(type(b[k]) is int and 0 < b[k] < 2**64 for k in
                ("native", "production", "reference", "expected", "actual", "resource", "epoch", "serial", "sequence")))
    require(b["floatMismatch"] == b["packedMismatch"] == 0)
    require(b["reference"] == b["production"] and b["expected"] == b["actual"])
    if b["status"] == 1:
        require(mask and b["production"] != b["native"])
    if b["status"] == 2:
        require(not mask)
    if not mask:
        require(b["native"] == b["production"])
    return {"verified": True, "status": b["status"], "weights": weights}


def timing_percentiles(row):
    buckets = row["buckets"]
    if len(buckets) != 14 or not row["count"] or sum(buckets) != row["count"]:
        return None
    result = {}
    for p in (50, 95, 99):
        total = 0
        for i, count in enumerate(buckets):
            total += count
            if total * 100 >= p * row["count"]:
                result[f"p{p}UpperUs"] = 2**i if i < 13 else row["max"] / 1000
                break
    return result


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("trace", type=Path)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--catalog", type=Path)
    args = parser.parse_args()
    summary, rows = load_rows(args.trace)
    if args.manifest:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        if (
            manifest.get("csv") != args.trace.name or
            manifest.get("installStatus") != "INSTALLED" or
            not manifest.get("installedSiteMask") or
            (summary["schema"] == 3 and any(
                manifest.get(key) != summary[wire] for key, wire in (
                    ("lostScopes", "lost_scopes"), ("filteredEvents", "filtered_events"),
                    ("capacityOmittedEvents", "capacity_omitted_events"), ("full", "full")
                )
            )) or
            manifest.get("eventCount") != len(rows) or
            manifest.get("captureEpoch") != summary["capture_epoch"] or
            any(manifest.get(key) != summary[key] for key in ("schema", "published", "dropped", "overwritten"))
        ):
            parser.error("manifest does not match this FERF trace")
    result = analyze(rows, summary)
    if args.manifest:
        rt = manifest.get("retarget", {})
        result["percentiles"] = {k: timing_percentiles(v) for k, v in rt.get("timingNs", {}).items()}
        if rt.get("measurement") == "ReplacementCommit":
            from tools.analysis.expression_asset import fingerprint, verify_history
            root = Path(__file__).resolve().parents[2]
            if not (root / "config").exists():
                root = Path(__file__).resolve().parents[1]
            profiles = [json.loads(path.read_bytes()) for path in (root / "config").glob("shinano-*.json")]
            profile, = [p for p in profiles if rt["replacementV2"] and fingerprint(p) == rt["replacementV2"][0]["fingerprint"]]
            result["replacementV2"] = verify_history(profile, rt)
        if rt.get("measurement") == "StrictCommit":
            samples = sorted(rt["batchWitnesses"], key=lambda w: w["sequence"])
            result["batchWitnesses"] = [
                {"sequence": w["sequence"], **(verify_batch_witness(w) if w["status"] else
                 {"verified": False, "reason": w["reason"]})} for w in samples]
            if not samples:
                parser.error("missing strict batch evidence")
    candidates = (
        Path(__file__).with_name("native_channels.json"),
        Path(__file__).resolve().parents[2] / "assets/data/native_channels.json",
    )
    catalog_path = args.catalog or next((path for path in candidates if path.is_file()), None)
    if catalog_path:
        catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
        names = dict(enumerate(catalog["names"]))
        observed = set()
        for sample in result["qualifiedDispatchSamples"]:
            sample["channelsByName"] = {names[index]: weight for index, weight in sample["channels"].items()}
            observed.update(sample["channelsByName"])
        result["observedChannels"] = sorted(observed)
        result["unobservedChannels"] = sorted(set(names.values()) - observed)
    text = json.dumps(result, indent=2)
    if args.json:
        args.json.write_text(text + "\n", encoding="utf-8")
    print(text)


if __name__ == "__main__":
    main()
