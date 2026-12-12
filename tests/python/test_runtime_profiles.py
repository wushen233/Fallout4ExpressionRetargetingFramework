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

RESET_IMAGES = [
    (
        "og",
        Path(
            r"E:\Workspaces\FO4\projects\DualWieldFramework\build\ghidra\input"
            r"\Fallout4-1.10.163.exe"
        ),
    ),
    (
        "ae",
        Path(r"research-local\binaries\ae\Fallout4.exe"),
    ),
    (
        "ae",
        Path(r"D:\UserData\Downloads\Fallout4 (1).exe"),
    ),
]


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


def test_ferf02_reset_calls_target_the_verified_helper() -> None:
    catalog = load_catalog()
    reset = catalog["ferf02_reset_contract"]
    for runtime_name in ("og", "ae"):
        runtime = reset[runtime_name]
        helper = int(runtime["reset_helper"], 16)
        for call_name in ("reset_call_1", "reset_call_2"):
            entry = runtime[call_name]
            call_rva = int(entry["rva"], 16)
            raw = bytes.fromhex(entry["bytes"])
            assert raw[0] == 0xE8
            displacement = int.from_bytes(raw[1:5], "little", signed=True)
            assert call_rva + 5 + displacement == helper
            assert int(entry["target"], 16) == helper

        for call_name, helper_name in (
            ("normal_commit_call", "normal_commit_helper"),
            ("feature_commit_call", "feature_commit_helper"),
            ("head_batch_call", "head_batch_call"),
        ):
            entry = runtime[call_name]
            call_rva = int(entry["rva"], 16)
            raw = bytes.fromhex(entry["bytes"])
            displacement = int.from_bytes(raw[1:5], "little", signed=True)
            expected = int(entry["target"], 16)
            assert call_rva + 5 + displacement == expected
            if call_name != "head_batch_call":
                assert expected == int(runtime[helper_name], 16)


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


def test_reset_contract_matches_actual_binaries() -> None:
    if not all(path.exists() for _, path in RESET_IMAGES):
        pytest.skip("local reset-contract images are not available")
    sys.path.insert(0, str(ROOT / "tools/research"))
    from pe_probe import load_pe, read_rva

    catalog = load_catalog()["ferf02_reset_contract"]
    for runtime_name, path in RESET_IMAGES:
        runtime = catalog[runtime_name]
        pe = load_pe(path)
        helper = int(runtime["reset_helper"], 16)
        assert read_rva(pe, helper, 16).hex() == runtime["reset_helper_prologue"]
        for call_name in ("reset_call_1", "reset_call_2"):
            entry = runtime[call_name]
            call_rva = int(entry["rva"], 16)
            raw = read_rva(pe, call_rva, 5)
            assert raw.hex() == entry["bytes"]
            displacement = int.from_bytes(raw[1:5], "little", signed=True)
            assert call_rva + 5 + displacement == helper

        for commit_call, commit_helper in (
            ("normal_commit_call", "normal_commit_helper"),
            ("feature_commit_call", "feature_commit_helper"),
        ):
            entry = runtime[commit_call]
            call_rva = int(entry["rva"], 16)
            raw = read_rva(pe, call_rva, 5)
            assert raw.hex() == entry["bytes"]
            displacement = int.from_bytes(raw[1:5], "little", signed=True)
            assert call_rva + 5 + displacement == int(runtime[commit_helper], 16)
            helper_rva = int(runtime[commit_helper], 16)
            assert read_rva(pe, helper_rva, 16).hex() == runtime[
                "normal_commit_prologue" if commit_call == "normal_commit_call"
                else "feature_commit_prologue"
            ]

        head_batch = runtime["head_batch_call"]
        head_call_rva = int(head_batch["rva"], 16)
        head_raw = read_rva(pe, head_call_rva, 5)
        assert head_raw.hex() == head_batch["bytes"]
        head_disp = int.from_bytes(head_raw[1:5], "little", signed=True)
        assert head_call_rva + 5 + head_disp == int(runtime["head_batch_wrapper"], 16)
        assert read_rva(
            pe, int(runtime["head_batch_wrapper"], 16), 16
        ).hex() == runtime["head_batch_wrapper_prologue"]


def test_ferf02_oracle_summary_accounts_for_all_images() -> None:
    summary = json.loads(
        (ROOT / "assets/data/ferf02_oracle_summary.json").read_text(encoding="utf-8")
    )
    images = summary["images"]
    assert len(images) == 3
    assert sum(item["passed"] for item in images.values()) == 72
    assert sum(item["checksPassed"] for item in images.values()) == 318
    assert all(item["failed"] == 0 for item in images.values())
