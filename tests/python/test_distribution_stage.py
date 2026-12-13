from pathlib import Path
import importlib.util
import io
import struct
import subprocess
import zipfile

import pytest

MODULE = Path(__file__).resolve().parents[2] / "tools/distribution/stage_candidate.py"
spec = importlib.util.spec_from_file_location("stage_candidate", MODULE)
stage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stage)


def zip_bytes(*names):
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w") as archive:
        for name in names:
            # Preserve raw malformed names even on Windows, where ZipInfo
            # normalizes path separators during initialization.
            entry = zipfile.ZipInfo("fixture")
            entry.filename = name
            archive.writestr(entry, "test")
    return buffer.getvalue()


def test_archive_path_and_crc():
    assert stage.archive_files(zip_bytes("LICENSE", "src/file.cpp")) == {"LICENSE", "src/file.cpp"}
    for name in ("../escape", "/absolute", "C:/absolute", "dir\\escape"):
        with pytest.raises(ValueError):
            stage.archive_files(zip_bytes(name))
    with pytest.raises(ValueError):
        stage.archive_files(zip_bytes("LICENSE", "license"))
    with pytest.raises(ValueError):
        stage.require_members(zip_bytes("LICENSE"), {"EXCEPTIONS"})


def test_source_archive_hash_gate():
    with pytest.raises(ValueError, match="SHA-256"):
        stage.checked_spdlog(zip_bytes("spdlog/LICENSE"))


def test_pe_and_embedded_commit_gate():
    revision = "a" * 40
    dll = bytearray(256)
    dll[:2] = b"MZ"
    struct.pack_into("<I", dll, 0x3C, 0x80)
    dll[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<H", dll, 0x84, 0x8664)
    struct.pack_into("<H", dll, 0x98, 0x20B)
    dll[0xA0:0xC8] = revision.encode()
    stage.check_dll(bytes(dll), revision)
    with pytest.raises(ValueError, match="commit"):
        stage.check_dll(bytes(dll), "b" * 40)
    struct.pack_into("<H", dll, 0x84, 0x14C)
    with pytest.raises(ValueError, match="AMD64"):
        stage.check_dll(bytes(dll), revision)


def test_clean_revision_and_tracked_archive(tmp_path):
    def git(*args):
        return subprocess.check_output(["git", "-C", str(tmp_path), *args])

    git("init", "-q")
    (tmp_path / "LICENSE").write_text("test", encoding="utf-8")
    (tmp_path / ".gitignore").write_text("local.tri\n", encoding="utf-8")
    git("add", "LICENSE", ".gitignore")
    git("-c", "user.name=FERF Test", "-c", "user.email=test@example.invalid",
        "commit", "-qm", "fixture")
    (tmp_path / "local.tri").write_bytes(b"ignored test fixture")
    revision = stage.clean_revision(tmp_path)
    assert stage.archive_files(stage.git_archive(tmp_path, revision)) == {".gitignore", "LICENSE"}
    with pytest.raises(ValueError, match="revision mismatch"):
        stage.clean_revision(tmp_path, "0" * 40)
    (tmp_path / "LICENSE").write_text("changed", encoding="utf-8")
    with pytest.raises(ValueError, match="dirty"):
        stage.clean_revision(tmp_path)


def test_configured_link_inventory_gate():
    revision = "a" * 40
    inventory = f"""The information of target(FERF):
    deps:
      -> commonlibf4 -> xmake.lua
      -> ferf_core -> xmake.lua
    links:
      -> spdlog -> packages
    defines:
      -> FERF_BUILD_COMMIT="{revision}"
      -> SPDLOG_COMPILED_LIB
      -> SPDLOG_USE_STD_FORMAT
      -> SPDLOG_WCHAR_TO_UTF8_SUPPORT
    linker (sh): cl.exe
      -> /libpath:C:\\packages\\spdlog\\v1.16.0\\lib spdlog.lib
The information of target(commonlibf4):
    deps:
      -> commonlib-shared -> xmake.lua
      -> dearmoddingui-api -> xmake.lua
The information of target(commonlib-shared):
    packages:
      -> spdlog -> xmake.lua
The information of target(dearmoddingui-api):
    kind: headeronly
The information of target(ferf_core):
    kind: static
"""
    assert stage.check_inventory(inventory, revision)["commonlib-shared"]["packages"] == ["spdlog"]
    with pytest.raises(ValueError):
        stage.check_inventory(inventory.replace("-> spdlog -> xmake.lua",
                                               "-> spdlog -> xmake.lua\n      -> glaze -> xmake.lua"), revision)
    with pytest.raises(ValueError):
        stage.check_inventory(inventory.replace("v1.16.0", "v1.17.0"), revision)
    with pytest.raises(ValueError):
        stage.check_inventory(inventory + "\nCOMMONLIB_OPTION_INI=1\n", revision)


@pytest.mark.parametrize("name", ["FERF.ini", "FERF.Shinano-Shadow.ini"])
def test_candidate_write_switches(name):
    text = (MODULE.parents[2] / "config" / name).read_text(encoding="utf-8")
    stage.check_write_defaults(text)
    for key in ("EnableRetargetWrite", "EnableControlledCommitExperiment",
                "EnableContinuousCommitExperiment", "EnablePersistentCommitExperiment",
                "EnableBatchCommitExperiment", "EnableReplacementCommitExperiment"):
        with pytest.raises(ValueError, match=key):
            stage.check_write_defaults(text.replace(f"{key}=0", f"{key}=1"))


def test_candidate_inventory():
    root = MODULE.parents[2]
    files = stage.candidate_files(root)
    assert stage.version(root) == "0.3.16"
    assert set(files) >= {p.relative_to(root).as_posix() for p in root.glob("docs/FERF-03C-R*.md")}
    assert {"config/shinano-split.json", "config/shinano-transport.json"} <= set(files)
