from __future__ import annotations

import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from offline_engine.record_model import (  # noqa: E402
    PRIMARY_LIMIT,
    PRIMARY_STRIDE,
    SECONDARY_LIMIT,
    SECONDARY_STRIDE,
    MorphTables,
    PrimaryMorphRecord,
    SecondaryMorphRecord,
    four_vertex_groups,
    tail_data_offset,
)


def build_primary_record() -> bytes:
    buffer = bytearray(PRIMARY_STRIDE)
    struct.pack_into("<Q", buffer, 0x00, 0x1122334455667788)
    struct.pack_into("<B", buffer, 0x08, 0)
    struct.pack_into("<Q", buffer, 0x10, 0x2000)
    struct.pack_into("<I", buffer, 0x20, 1)
    struct.pack_into("<f", buffer, 0x28, 0.5)
    struct.pack_into("<I", buffer, 0x2C, 12)
    struct.pack_into("<I", buffer, 0x30, 271)
    struct.pack_into("<I", buffer, 0x34, 7)
    return bytes(buffer)


def test_primary_record_layout() -> None:
    record = PrimaryMorphRecord.parse(build_primary_record())
    assert record.name_handle == 0x1122334455667788
    assert record.data_pointer == 0x2000
    assert record.data_present == 1
    assert record.scale == 0.5
    assert record.packed_vertex_count == 12
    assert record.model_vertex_count == 271
    assert record.run_count == 7


def test_secondary_record_stride_differs() -> None:
    assert PRIMARY_STRIDE == 0x38
    assert SECONDARY_STRIDE == 0x30
    record = SecondaryMorphRecord.parse(bytes(SECONDARY_STRIDE))
    assert len(record.raw) == SECONDARY_STRIDE


def test_index_domain_boundaries() -> None:
    tables = MorphTables(0x1000, 271, 0x2000, 271)
    assert tables.resolve(0) == ("primary", 0)
    assert tables.resolve(PRIMARY_LIMIT - 1) == ("primary", PRIMARY_LIMIT - 1)
    assert tables.resolve(PRIMARY_LIMIT) == ("secondary", 0)
    assert tables.resolve(SECONDARY_LIMIT - 1) == ("secondary", SECONDARY_LIMIT - 1 - PRIMARY_LIMIT)
    assert tables.resolve(SECONDARY_LIMIT) is None
    assert tables.resolve(256) is None


def test_four_vertex_grouping_and_tail_offset() -> None:
    assert four_vertex_groups(0) == 0
    assert four_vertex_groups(3) == 0
    assert four_vertex_groups(4) == 4
    assert four_vertex_groups(271) == 268
    assert tail_data_offset(12) == 72
