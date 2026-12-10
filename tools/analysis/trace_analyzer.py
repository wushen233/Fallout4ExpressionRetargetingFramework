#!/usr/bin/env python3
"""Analyze a FERF bounded runtime trace CSV."""

from __future__ import annotations

import argparse
import csv
import json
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
}


@dataclass(frozen=True)
class Row:
    sequence: int
    event_id: int
    scope: int
    parent_scope: int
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


def load_rows(path: Path) -> tuple[dict[str, int], list[Row]]:
    summary: dict[str, int] = {}
    rows: list[Row] = []
    with path.open(newline="", encoding="utf-8-sig") as stream:
        reader = csv.reader(stream)
        first = next(reader, [])
        if first and first[0] == "published":
            summary = {
                "published": int(first[1]),
                "dropped": int(first[3]),
                "overwritten": int(first[5]),
            }
            first = next(reader, [])
        if not first:
            raise ValueError("missing CSV header")
        if first[0] != "sequence":
            raise ValueError(f"unexpected CSV header: {first[0]}")
        for values in reader:
            if len(values) != len(first):
                raise ValueError(f"row width {len(values)} != {len(first)}")
            rows.append(
                Row(
                    sequence=int(values[0]),
                    event_id=int(values[1]),
                    scope=int(values[2]),
                    parent_scope=int(values[3]),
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

    incomplete_event_ids = sorted(
        event_id
        for event_id, event_rows in events.items()
        if not any(row.enter for row in event_rows) or not any(not row.enter for row in event_rows)
    )
    complete_scopes = 0
    incomplete_scopes = 0
    reset_without_batch = 0
    batch_without_reset = 0
    for scope, scope_rows in scopes.items():
        enter_ids = {row.event_id for row in scope_rows if row.enter}
        exit_ids = {row.event_id for row in scope_rows if not row.enter}
        if enter_ids == exit_ids:
            complete_scopes += 1
        else:
            incomplete_scopes += 1

        reset_ids = [
            row.event_id for row in scope_rows
            if row.enter and row.site in (0, 1)
        ]
        batch_ids = [
            row.event_id for row in scope_rows
            if row.enter and row.site in (5, 6)
        ]
        if reset_ids and not batch_ids:
            reset_without_batch += 1
        if batch_ids and not reset_ids:
            batch_without_reset += 1

    shape_to_geometry: dict[str, set[str]] = defaultdict(set)
    geometry_to_shape: dict[str, set[str]] = defaultdict(set)
    duplicate_shapes: Counter[str] = Counter()
    duplicate_geometries: Counter[str] = Counter()
    for row in ordered:
        if row.shape != "0":
            duplicate_shapes[row.shape] += 1
            if row.geometry != "0":
                shape_to_geometry[row.shape].add(row.geometry)
        if row.geometry != "0":
            duplicate_geometries[row.geometry] += 1
            if row.shape != "0":
                geometry_to_shape[row.geometry].add(row.shape)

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
        "incompleteEventIds": incomplete_event_ids,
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


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("trace", type=Path)
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()
    summary, rows = load_rows(args.trace)
    result = analyze(rows, summary)
    text = json.dumps(result, indent=2)
    if args.json:
        args.json.write_text(text + "\n", encoding="utf-8")
    print(text)


if __name__ == "__main__":
    main()
