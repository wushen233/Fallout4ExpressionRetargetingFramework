"""MorphRecord and index-domain models used by the offline harness.

These models encode only what the FERF-01 binary audit proved. They are not a
replacement for executing the native evaluator in Unicorn.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass

PRIMARY_STRIDE = 0x38
SECONDARY_STRIDE = 0x30
PRIMARY_LIMIT = 176
SECONDARY_LIMIT = 255


@dataclass(frozen=True)
class PrimaryMorphRecord:
    name_handle: int
    record_type: int
    data_pointer: int
    data_present: int
    scale: float
    packed_vertex_count: int
    model_vertex_count: int
    run_count: int
    raw: bytes

    @classmethod
    def parse(cls, data: bytes, offset: int = 0) -> "PrimaryMorphRecord":
        raw = data[offset : offset + PRIMARY_STRIDE]
        if len(raw) != PRIMARY_STRIDE:
            raise ValueError("primary record is truncated")
        (
            name_handle,
            record_type,
            data_pointer,
            data_present,
            scale,
            packed_vertex_count,
            model_vertex_count,
            run_count,
        ) = struct.unpack_from("<Q B 7x Q 8x I 4x f I I I", raw)
        return cls(
            name_handle=name_handle,
            record_type=record_type,
            data_pointer=data_pointer,
            data_present=data_present,
            scale=scale,
            packed_vertex_count=packed_vertex_count,
            model_vertex_count=model_vertex_count,
            run_count=run_count,
            raw=bytes(raw),
        )


@dataclass(frozen=True)
class SecondaryMorphRecord:
    raw: bytes

    @classmethod
    def parse(cls, data: bytes, offset: int = 0) -> "SecondaryMorphRecord":
        raw = data[offset : offset + SECONDARY_STRIDE]
        if len(raw) != SECONDARY_STRIDE:
            raise ValueError("secondary record is truncated")
        return cls(raw=bytes(raw))


@dataclass(frozen=True)
class MorphTables:
    primary_pointer: int
    primary_count: int
    secondary_pointer: int
    secondary_count: int

    def resolve(self, index: int) -> tuple[str, int] | None:
        if 0 <= index < PRIMARY_LIMIT:
            return ("primary", index)
        if PRIMARY_LIMIT <= index < SECONDARY_LIMIT:
            return ("secondary", index - PRIMARY_LIMIT)
        return None


def four_vertex_groups(vertex_count: int) -> int:
    return vertex_count & ~0x3


def tail_data_offset(packed_vertex_count: int) -> int:
    return packed_vertex_count * 6
