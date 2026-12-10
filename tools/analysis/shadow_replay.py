#!/usr/bin/env python3
"""Replay accepted native arguments against the C++ synthetic shadow catalog."""

import argparse
import hashlib
import json
import subprocess
from collections import defaultdict
from pathlib import Path

from trace_analyzer import analyze, load_rows


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("csv", type=Path)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("runner", type=Path)
    args = parser.parse_args()
    meta, rows = load_rows(args.csv)
    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    keys = {"captureEpoch": "capture_epoch", "eventCount": "published",
            "schema": "schema", "dropped": "dropped", "overwritten": "overwritten",
            "lostScopes": "lost_scopes", "capacityOmittedEvents": "capacity_omitted_events"}
    if (
        meta["schema"] != 3 or manifest.get("csv") != args.csv.name or
        manifest.get("installStatus") != "INSTALLED" or
        manifest.get("installedSiteMask") != 0x3FF or
        not all(manifest.get(key) == meta[field] for key, field in keys.items())
    ):
        parser.error("trace and installed scoped manifest do not match")
    result = analyze(rows, meta)
    if result["captureLoss"] or result["incompleteScopes"]:
        parser.error("strict replay requires complete, loss-free retained evidence")
    frames = [row for row in result["qualifiedDispatchSamples"] if row["strictUpdateWitness"]]
    if not frames:
        parser.error("no strict dispatch input")
    wire = []
    by_geometry = defaultdict(list)
    for frame in frames:
        channels = frame["channels"]
        wire.append(" ".join([str(len(channels)), *(
            f"{index} {value:.9g}" for index, value in channels.items()
        )]))
        if 2 in channels:
            by_geometry[(frame["geometry"], frame["morphData"])].append(channels[2])
    run = subprocess.run([str(args.runner.resolve()), "--replay-shadow"],
                         input="\n".join(wire), text=True, capture_output=True, check=True)
    total, positive, absent, zero = map(int, run.stdout.split())
    print(json.dumps({
        "captureId": manifest["captureId"],
        "epoch": meta["capture_epoch"],
        "traceSha256": hashlib.sha256(args.csv.read_bytes()).hexdigest(),
        "frames": total, "jawOpenPositive": positive, "jawOpenAbsent": absent,
        "jawOpenExplicitZero": zero, "geometrySeriesLengths": sorted(map(len, by_geometry.values())),
        "distinctJawOpenSeries": len({tuple(series) for series in by_geometry.values()}),
        "catalog": "synthetic", "modes": ["Additive", "ReplaceMapped"],
    }, indent=2))


if __name__ == "__main__":
    main()
