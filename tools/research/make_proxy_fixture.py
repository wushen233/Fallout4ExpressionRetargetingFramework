#!/usr/bin/env python3
"""Generate an original four-vertex FRTRI003 fixture for offline tests."""

import argparse
import hashlib
import json
import struct
from pathlib import Path

NAME = "FERF_Test_Mouth_Open"


def make_fixture(destination):
    vertices = ((-1.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))
    faces = ((0, 2, 1), (0, 1, 3), (0, 3, 2), (1, 2, 3))
    topology = b"".join(struct.pack("<III", *face) for face in faces)
    neutral = b"".join(struct.pack("<fff", *vertex) for vertex in vertices)
    scale = 0.01
    stored_delta = (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -25)
    name = NAME.encode("ascii") + bytes(1)
    header = b"FRTRI003" + struct.pack("<10I", len(vertices), len(faces), 0, 0, 0, 0, 0, 1, 0, 0) + bytes(16)
    record = struct.pack("<I", len(name)) + name + struct.pack("<f12h", scale, *stored_delta)
    data = header + neutral + topology + record
    destination.mkdir(parents=True, exist_ok=True)
    (destination / f"{NAME}.tri").write_bytes(data)
    (destination / "fixture.json").write_text(json.dumps({
        "sourceChannel": "JawOpen", "sourceIndex": 2, "target": NAME,
        "assetRole": "offline synthetic fixture", "vertices": len(vertices), "triangles": len(faces),
        "topologySha256": hashlib.sha256(topology).hexdigest(),
        "triSha256": hashlib.sha256(data).hexdigest(),
        "neutralSha256": hashlib.sha256(neutral).hexdigest(),
        "fullWeightDelta": {"vertex": 3, "xyz": [0, 0, -0.25]},
        "actor": None, "headPart": None, "nativeNames": [],
    }, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("destination", type=Path)
    make_fixture(parser.parse_args().destination)
