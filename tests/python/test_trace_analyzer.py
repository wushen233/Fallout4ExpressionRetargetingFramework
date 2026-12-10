from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from analysis.trace_analyzer import Row, analyze  # noqa: E402


def row(sequence: int, event_id: int, scope: int, site: int, enter: bool, thread: int = 7) -> Row:
    return Row(
        sequence=sequence,
        event_id=event_id,
        scope=scope,
        parent_scope=0 if scope == event_id else scope,
        nesting=0,
        thread=thread,
        site=site,
        enter=enter,
        shape="0x100",
        geometry="0x200",
        morph_data="0x300",
        base="0x400",
        resource_argument="0",
        auxiliary="0",
        count=1,
        flag=0,
        native_snapshot=False,
        indices="",
        weights="",
        generation="UNKNOWN",
        buffer="UNKNOWN",
    )


def test_normal_scope_and_reset_batch_correlation() -> None:
    rows = [
        row(1, 1, 1, 0, True),
        row(2, 1, 1, 0, False),
        row(3, 2, 1, 5, True),
        row(4, 2, 1, 5, False),
    ]
    result = analyze(rows, {"published": 4, "dropped": 0, "overwritten": 0})
    assert result["completeScopes"] == 1
    assert result["resetWithoutBatch"] == 0
    assert result["batchWithoutReset"] == 0


def test_reentrant_missing_multithread_and_unordered() -> None:
    rows = [
        row(3, 2, 1, 3, True, thread=9),
        row(1, 1, 1, 0, True, thread=7),
        row(4, 2, 1, 3, False, thread=9),
        row(2, 1, 1, 0, False, thread=7),
    ]
    result = analyze(rows, {"published": 4, "dropped": 2, "overwritten": 0})
    assert result["completeScopes"] == 1
    assert result["outOfOrderRows"] > 0
    assert result["reentrantRows"] == 0
    assert set(result["threads"]) == {"7", "9"}


def test_missing_exit_and_duplicate_tokens() -> None:
    rows = [
        row(1, 1, 1, 0, True),
        row(2, 2, 1, 5, True),
        row(3, 2, 1, 5, False),
        row(4, 3, 1, 5, True),
    ]
    result = analyze(rows, {"published": 4, "dropped": 0, "overwritten": 1})
    assert result["incompleteScopes"] == 1
    assert 1 in result["incompleteEventIds"]
    assert result["duplicateGeometryTokens"]["0x200"] == 4
    assert result["resetWithoutBatch"] == 0
