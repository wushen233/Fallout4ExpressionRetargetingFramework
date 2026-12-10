from __future__ import annotations

import os
import subprocess
import sys
from dataclasses import replace
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from analysis.trace_analyzer import analyze, load_rows  # noqa: E402


@pytest.fixture(scope="module")
def traces(tmp_path_factory):
    executable = os.getenv("FERF_TEST_EXE")
    if not executable:
        pytest.skip("set FERF_TEST_EXE to the built C++ test runner")
    prefix = tmp_path_factory.mktemp("ferf") / "trace"
    subprocess.run([executable, "--export-trace-fixtures", str(prefix)], check=True)
    return {variant: load_rows(Path(f"{prefix}.{variant}.csv")) for variant in ("empty", "events", "wrapped")}


def test_cpp_export_to_analyzer(traces):
    meta, rows = traces["empty"]
    assert analyze(rows, meta)["rows"] == 0
    assert meta["capture_epoch"] == 1
    meta, rows = traces["events"]
    assert meta["capture_epoch"] == 2
    assert {(row.indices, row.weights) for row in rows if row.native_snapshot} == {("1|2", "0.5|0.25")}
    assert {(row.indices, row.weights) for row in rows if not row.native_snapshot} == {("", "")}
    result = analyze(rows, meta)
    assert result["completeScopes"] == result["resetBatchScopes"] == 1
    assert result["correlatedHeadParts"] == 2
    assert result["unknownHeadPartCalls"] == 0


@pytest.mark.parametrize("edit", ["cross_thread", "missing_root", "duplicate_id", "lost_pair", "wrong_epoch", "exit_first", "wrong_parent"])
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
    elif edit == "lost_pair":
        child = rows[1].event_id
        rows = [row for row in rows if row.event_id != child]
        rows = [replace(row, sequence=index) for index, row in enumerate(rows, 1)]
        meta.update(published=len(rows), dropped=2)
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
    assert result["correlatedHeadParts"] == 0


def test_wraparound(traces):
    meta, rows = traces["wrapped"]
    assert len(rows) == 1024 and meta["overwritten"] == 176
    result = analyze(rows, meta)
    assert result["captureLoss"]
    assert result["completeScopes"] == 512
