from __future__ import annotations

import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load_catalog() -> dict:
    return json.loads((ROOT / "assets/data/native_channels.json").read_text(encoding="utf-8"))


def test_catalog_is_complete_and_unique() -> None:
    catalog = load_catalog()
    names = catalog["names"]
    assert catalog["channel_count"] == 54
    assert len(names) == 54
    assert len(set(names)) == 54
    assert names[0] == "BrowSqueeze"
    assert names[2] == "JawOpen"
    assert names[52] == "LookLeft"
    assert names[53] == "LookRight"


def test_og_and_ae_evidence_agree() -> None:
    catalog = load_catalog()
    runtimes = catalog["runtimes"]
    og = runtimes["og-1.10.163-public-ip-igkbdpzu"]
    ae = runtimes["ae-1.11.240-public-ip-pdocvpmd"]
    assert og["channel_count"] == ae["channel_count"] == 54
    assert [item["canonical_name"] for item in og["channels"]] == catalog["names"]
    assert [item["canonical_name"] for item in ae["channels"]] == catalog["names"]
    assert og["table_stride"] == ae["table_stride"] == "0x10"


def test_cpp_table_matches_extracted_catalog() -> None:
    source = (ROOT / "src/core/channel_catalog.cpp").read_text(encoding="utf-8")
    entries = re.findall(r'\{\s*(\d+),\s*"([^"]+)",', source)
    extracted = [(int(index), name) for index, name in entries]
    assert len(extracted) == 54
    catalog = load_catalog()
    assert [name for _, name in extracted] == catalog["names"]
    assert [index for index, _ in extracted] == list(range(54))
