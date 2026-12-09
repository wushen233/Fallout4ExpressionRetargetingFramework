from __future__ import annotations

import json
import re
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]

BINARIES = {
    "og-1.10.163": (
        Path(r"E:\Workspaces\FO4\projects\DualWieldFramework\build\ghidra\input\Fallout4-1.10.163.exe"),
        0x2A53B20,
        0x5A00F00,
    ),
    "ae-1.11.240": (
        Path(r"D:\UserData\Downloads\Fallout4 (1).exe"),
        0x1074C0,
        0x3216E10,
    ),
}


def load_catalog() -> dict:
    return json.loads((ROOT / "assets/data/native_rva_catalog.json").read_text(encoding="utf-8"))


def test_profiles_are_independent() -> None:
    catalog = load_catalog()
    og = catalog["runtimes"]["og-1.10.163"]["functions"]
    ae = catalog["runtimes"]["ae-1.11.240"]["functions"]
    for name in ("ApplyMorphs", "GeometryEvaluator", "NamedApply", "Registration"):
        assert og[name]["rva"] != ae[name]["rva"]
    assert catalog["runtimes"]["og-1.10.163"]["sha256"] != catalog["runtimes"]["ae-1.11.240"]["sha256"]


def test_call_sites_target_apply_morphs() -> None:
    catalog = load_catalog()
    for runtime_name in ("og-1.10.163", "ae-1.11.240"):
        runtime = catalog["runtimes"][runtime_name]
        apply_morphs = int(runtime["functions"]["ApplyMorphs"]["rva"], 16)
        for wrapper in ("BatchCall", "SingleCall"):
            entry = runtime["functions"][wrapper]
            call_rva = int(entry["rva"], 16)
            raw = bytes.fromhex(entry["bytes"])
            assert raw[0] == 0xE8
            displacement = int.from_bytes(raw[1:5], "little", signed=True)
            assert call_rva + 5 + displacement == apply_morphs


def test_index_domain_matches_native_branches() -> None:
    catalog = load_catalog()
    assert catalog["index_domain"]["0-175"] == "primary table"
    assert catalog["index_domain"]["176-254"] == "secondary table, index-176"
    assert catalog["morph_record_abi"]["primary"]["record_stride"] == "0x38"
    assert catalog["morph_record_abi"]["secondary"]["record_stride"] == "0x30"


def test_plugin_constants_match_catalog() -> None:
    catalog = load_catalog()
    source = (ROOT / "src/plugin/runtime_gate.cpp").read_text(encoding="utf-8")
    pattern = re.compile(
        r"Kind::[A-Za-z0-9_]+,\s*"
        r'"[^"]+",\s*'
        r"(0x[0-9A-Fa-f]+),\s*"
        r"kApplyMorphsPrologue,\s*"
        r"(0x[0-9A-Fa-f]+),\s*"
        r"(0x[0-9A-Fa-f]+)",
        re.S,
    )
    matches = list(pattern.finditer(source))
    assert len(matches) == 2

    catalog_functions = [
        catalog["runtimes"]["og-1.10.163"]["functions"],
        catalog["runtimes"]["ae-1.11.240"]["functions"],
    ]
    matched_apply_rvas = set()
    for match in matches:
        apply_rva = int(match.group(1), 16)
        functions = next(
            item for item in catalog_functions if int(item["ApplyMorphs"]["rva"], 16) == apply_rva
        )
        matched_apply_rvas.add(apply_rva)
        assert int(match.group(2), 16) == int(functions["BatchCall"]["rva"], 16)
        assert int(match.group(3), 16) == int(functions["SingleCall"]["rva"], 16)
        assert functions["ApplyMorphs"]["prologue"] == "48895c240848896c2410488974241857"
    assert len(matched_apply_rvas) == 2


def test_actual_binaries_match_catalog() -> None:
    if not all(path.exists() for path, _, _ in BINARIES.values()):
        pytest.skip("local game binaries are not available")
    sys.path.insert(0, str(ROOT / "tools/research"))
    from extract_channels import extract
    from pe_probe import load_pe, read_rva

    catalog = load_catalog()
    public_catalog = json.loads(
        (ROOT / "assets/data/native_channels.json").read_text(encoding="utf-8")
    )
    for runtime_name, (path, initializer, table) in BINARIES.items():
        runtime = extract(path, initializer, table)
        expected_names = public_catalog["names"]
        assert [item["canonical_name"] for item in runtime["channels"]] == expected_names
        expected_binary = catalog["runtimes"][runtime_name]
        assert runtime["binary"]["sha256"] == expected_binary["sha256"]
        assert runtime["binary"]["version"] == expected_binary["version"]
        assert runtime["binary"]["size"] == expected_binary["size"]

        functions = catalog["runtimes"][runtime_name]["functions"]
        pe = load_pe(path)
        apply_morphs = int(functions["ApplyMorphs"]["rva"], 16)
        prologue = read_rva(pe, apply_morphs, 16)
        assert prologue.hex() == functions["ApplyMorphs"]["prologue"]

        for wrapper in ("BatchCall", "SingleCall"):
            entry = functions[wrapper]
            call_rva = int(entry["rva"], 16)
            raw = read_rva(pe, call_rva, 5)
            assert raw.hex() == entry["bytes"]
            displacement = int.from_bytes(raw[1:5], "little", signed=True)
            assert call_rva + 5 + displacement == apply_morphs
