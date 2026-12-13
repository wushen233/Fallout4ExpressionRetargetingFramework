#!/usr/bin/env python3
"""Create an isolated Shinano Head.tri overlay from an owner-provided asset."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

TARGET_NAME = "FERF_Test_Mouth_Open"
SOURCE_NAME = "JawOpen"


def fnv1a(data: bytes) -> str:
    value = 0xCBF29CE484222325
    for byte in data:
        value = ((value ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return f"{value:016X}"


def records(data: bytes):
    if len(data) < 0x40 or data[:8] != b"FRTRI003":
        raise ValueError("not FRTRI003")
    vertices, triangles = struct.unpack_from("<II", data, 8)
    count = struct.unpack_from("<I", data, 0x24)[0]
    offset = 0x40 + vertices * 12 + triangles * 12 + vertices * 8 + triangles * 12
    result = []
    for ordinal in range(count):
        name_length = struct.unpack_from("<I", data, offset)[0]
        offset += 4
        if not 0 < name_length < 256 or offset + name_length > len(data):
            raise ValueError("invalid morph name")
        name = data[offset:offset + name_length].rstrip(b"\0").decode("ascii")
        offset += name_length
        scale = struct.unpack_from("<f", data, offset)[0]
        offset += 4
        end = offset + vertices * 6
        if end > len(data):
            raise ValueError("truncated morph delta")
        result.append((ordinal, name, scale, data[offset:end]))
        offset = end
    if offset != len(data):
        raise ValueError("unexpected trailing data")
    return vertices, triangles, count, result


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--manifest", type=Path)
    args = parser.parse_args()
    source = args.source.read_bytes()
    vertices, triangles, count, parsed = records(source)
    by_name = {name: item for item in parsed for _, name, _, _ in [item]}
    if TARGET_NAME in by_name:
        raise ValueError("target record already exists")
    if SOURCE_NAME not in by_name:
        raise ValueError("JawOpen source record is absent")
    _, _, scale, delta = by_name[SOURCE_NAME]
    name = TARGET_NAME.encode("ascii") + b"\0"
    appended = struct.pack("<I", len(name)) + name + struct.pack("<f", scale) + delta
    output = bytearray(source)
    struct.pack_into("<I", output, 0x24, count + 1)
    output.extend(appended)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(output)
    vertex_bytes = vertices * 12
    index_bytes = triangles * 12
    positions = source[0x40:0x40 + vertex_bytes]
    topology = source[0x40 + vertex_bytes:0x40 + vertex_bytes + index_bytes]
    manifest = {
        "source": str(args.source),
        "sourceSha256": hashlib.sha256(source).hexdigest(),
        "output": str(args.output),
        "outputSha256": hashlib.sha256(output).hexdigest(),
        "vertexCount": vertices,
        "triangleCount": triangles,
        "targetRecord": TARGET_NAME,
        "targetOrdinal": count,
        "sourceRecord": SOURCE_NAME,
        "sourceOrdinal": by_name[SOURCE_NAME][0],
        "scale": scale,
        "deltaSha256": hashlib.sha256(delta).hexdigest(),
        "neutralHash": fnv1a(positions),
        "topologyHash": fnv1a(topology),
        "overlayPath": "Meshes/Avatars/Shinano/Head.tri",
    }
    if args.manifest:
        args.manifest.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
