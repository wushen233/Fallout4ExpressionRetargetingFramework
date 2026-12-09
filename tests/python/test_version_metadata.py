from __future__ import annotations

import re
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]


def pack(major: int, minor: int, patch: int, build: int = 0) -> int:
    return ((major & 0xFF) << 24) | ((minor & 0xFF) << 16) | ((patch & 0xFFF) << 4) | (build & 0xF)


def test_runtime_constants_are_packed_from_their_version_fields() -> None:
    source = (ROOT / "include/ferf/version.h").read_text(encoding="utf-8")
    ae = re.search(
        r"kAeRuntimeVersion\s*=\s*PackRuntimeVersion\((\d+),\s*(\d+),\s*(\d+)\)",
        source,
    )
    og = re.search(
        r"kOgRuntimeVersion\s*=\s*PackRuntimeVersion\((\d+),\s*(\d+),\s*(\d+)\)",
        source,
    )
    assert og is not None
    assert ae is not None
    assert pack(*(int(value) for value in og.groups())) == 0x010A0A30
    assert pack(*(int(value) for value in ae.groups())) == 0x010B0F00


def test_plugin_metadata_template_is_dual_runtime_and_rva_based() -> None:
    template = (ROOT / "config/commonlibf4-plugin.cpp.in").read_text(encoding="utf-8")
    assert "F4SE::RUNTIME_1_10_163" in template
    assert "F4SE::RUNTIME_1_11_240" in template
    assert "F4SE::RUNTIME_LATEST" not in template
    assert "UsesAddressLibrary(${COMMONLIBF4_OPTION_ADDRESS_LIBRARY})" in template


def test_xmake_selects_metadata_options() -> None:
    xmake = (ROOT / "xmake.lua").read_text(encoding="utf-8")
    assert "plugin_template" in xmake
    assert "sig_scanning = false" in xmake
    assert "address_library = false" in xmake
    assert "layout_dependent = true" in xmake


def test_generated_plugin_metadata_when_present() -> None:
    generated = list(ROOT.glob("build/.gens/FERF/**/commonlibf4-plugin.cpp"))
    if not generated:
        pytest.skip("FERF plugin was not built in this environment")
    text = generated[0].read_text(encoding="utf-8")
    assert "UsesAddressLibrary(false)" in text
    assert "UsesAddressLibraryNG(false)" in text
    assert "RUNTIME_1_10_163" in text
    assert "RUNTIME_1_11_240" in text
