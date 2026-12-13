#!/usr/bin/env python3
"""Prepare an experimental OG read-only FERF candidate and its source.

Inputs must come from the same successful build job. Validate the configured
link inventory, exact source revisions, dependency recipe/source and package
integrity. This is not an independent binary linker map or a live game test.
"""

from __future__ import annotations

import argparse
import configparser
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess
import sys
import zipfile

PINS = {
    "commonlibf4": "0a06cb76c87db1c7b994772327b0b453899e7531",
    "commonlib-shared": "5408d22adf937cc00e0ccd4bdeef66021172884d",
    "dearmoddingui-api": "acabd633c9d3b9c774247c635b6fe2a22f9807ea",
}
SPDLOG_VERSION = "v1.16.0"
SPDLOG_SHA256 = "3d25808d2fc4db86621a46855800c99ab5734999b61c4cbf9470edf631555397"
SPDLOG_URL = "https://github.com/gabime/spdlog/archive/refs/tags/v1.16.0.zip"


def git(root: Path, *args: str) -> bytes:
    return subprocess.check_output(["git", "-C", str(root), *args])


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def clean_revision(root: Path, expected: str | None = None) -> str:
    revision = git(root, "rev-parse", "HEAD").decode().strip()
    if not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError(f"invalid Git revision: {root}")
    if expected is not None and revision != expected:
        raise ValueError(f"revision mismatch: {root}")
    if git(root, "status", "--porcelain", "--ignore-submodules=none").strip():
        raise ValueError(f"dirty source checkout: {root}")
    return revision


def archive_files(data: bytes) -> set[str]:
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        if archive.testzip() is not None:
            raise ValueError("archive CRC mismatch")
        names = set()
        for item in archive.infolist():
            # ZipInfo.filename may normalize Windows separators or truncate NULs.
            # Inspect the original central-directory name before normalization.
            name = item.orig_filename.rstrip("/")
            parts = PurePosixPath(name)
            if not name or "\\" in name or "\0" in name or parts.is_absolute() or ".." in parts.parts or ":" in name:
                raise ValueError(f"unsafe archive member: {name}")
            key = name.casefold()
            if key in names:
                raise ValueError(f"duplicate archive member: {name}")
            names.add(key)
        return {item.filename for item in archive.infolist() if not item.is_dir()}


def git_archive(root: Path, revision: str, *paths: str) -> bytes:
    data = git(root, "archive", "--format=zip", revision, *paths)
    archive_files(data)
    return data


def checked_spdlog(data: bytes) -> None:
    if sha256(data) != SPDLOG_SHA256:
        raise ValueError("spdlog archive SHA-256 mismatch")
    names = archive_files(data)
    if not any(name.endswith("/LICENSE") for name in names):
        raise ValueError("spdlog license is missing")


def check_dll(data: bytes, revision: str) -> None:
    if len(data) < 64 or data[:2] != b"MZ":
        raise ValueError("invalid DOS header")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if pe > len(data) - 26 or data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("invalid PE header")
    if struct.unpack_from("<H", data, pe + 4)[0] != 0x8664:
        raise ValueError("not AMD64")
    if struct.unpack_from("<H", data, pe + 24)[0] != 0x20B:
        raise ValueError("not PE32+")
    if revision.encode("ascii") not in data:
        raise ValueError("missing source commit identity")


def require_members(data: bytes, required: set[str]) -> None:
    if not required <= archive_files(data):
        raise ValueError(f"missing source/notice files: {required - archive_files(data)}")


def check_inventory(raw: str, revision: str) -> dict:
    text = re.sub(r"\x1b\[[0-9;]*m", "", raw)
    expected_targets = {"FERF", "ferf_core", "commonlibf4", "commonlib-shared", "dearmoddingui-api"}
    sections: dict[str, dict[str, set[str]]] = {}
    target = ""
    section = ""
    for line in text.splitlines():
        header = re.fullmatch(r"\s*The information of target\(([^)]+)\):\s*", line)
        if header:
            target = header.group(1)
            if target in sections:
                raise ValueError(f"duplicate target inventory: {target}")
            sections[target] = {}
            section = ""
            continue
        if not target:
            continue
        heading = re.match(r"^\s{4}([a-zA-Z_]+):\s*$", line)
        if heading:
            section = heading.group(1)
            continue
        if re.match(r"^\s{4}\S.*:", line):
            section = ""
            continue
        if section in ("deps", "links", "packages"):
            entry = re.match(r"\s*->\s+(.+?)\s+->", line)
            if entry:
                sections[target].setdefault(section, set()).add(entry.group(1).strip())
    if set(sections) != expected_targets:
        raise ValueError("missing or unexpected target inventory")
    if sections["FERF"].get("deps", set()) != {"commonlibf4", "ferf_core"}:
        raise ValueError("unexpected FERF direct dependencies")
    if sections["commonlibf4"].get("deps", set()) != {"commonlib-shared", "dearmoddingui-api"}:
        raise ValueError("unexpected CommonLibF4 direct dependencies")
    if sections["commonlib-shared"].get("packages", set()) != {"spdlog"}:
        raise ValueError("unexpected CommonLib package set")
    for target, items in sections.items():
        if items.get("packages", set()) - {"spdlog"}:
            raise ValueError(f"unexpected package in {target}")
        if items.get("links", set()) - (expected_targets | {"spdlog"}):
            raise ValueError(f"unexpected non-system link in {target}")
        if items.get("deps", set()) - expected_targets:
            raise ValueError(f"unexpected target dependency in {target}")
    normalized = text.replace("\\", "/").lower()
    if (
        revision not in text
        or "/spdlog/v1.16.0/" not in normalized
        or "spdlog.lib" not in normalized
        or any(name not in text for name in (
            "SPDLOG_COMPILED_LIB", "SPDLOG_USE_STD_FORMAT", "SPDLOG_WCHAR_TO_UTF8_SUPPORT"))
        or re.search(r"\bCOMMONLIB_OPTION_(INI|JSON|TOML|XBYAK|RANDOM)\b", text)
    ):
        raise ValueError("unexpected spdlog build configuration or commit")
    return {target: {name: sorted(values) for name, values in items.items()}
            for target, items in sections.items()}


def candidate_files(root):
    paths = sorted(root.glob("docs/FERF-03C-R*.md")) + sorted(root.glob("config/shinano-*.json"))
    files = [p.relative_to(root).as_posix() for p in paths]
    for required in ("docs/FERF-03C-R13.md", "docs/FERF-03C-R14.md", "config/shinano-split.json",
                     "config/shinano-transport.json"):
        if required not in files:
            raise ValueError("missing candidate input " + required)
    return files


def version(root):
    header = (root / "include/ferf/version.h").read_text()
    value = ".".join(re.search(r"kVersion" + key + r" = (\d+);", header)[1]
                     for key in ("Major", "Minor", "Patch"))
    lua = (root / "xmake.lua").read_text()
    if f'set_version("{value}")' not in lua or f'version = "{value}"' not in lua:
        raise ValueError("DLL version mismatch")
    for path in ("tools/build/compile-upstream.ps1", ".github/workflows/plugin-compile.yml"):
        if f"FERF-{value}-OG-Shadow-" not in (root / path).read_text():
            raise ValueError("artifact version mismatch")
    return value


def check_write_defaults(text: str) -> None:
    config = configparser.ConfigParser(interpolation=None)
    config.read_string(text)
    for key in ("EnableRetargetWrite", "EnableControlledCommitExperiment",
                "EnableContinuousCommitExperiment", "EnablePersistentCommitExperiment",
                "EnableBatchCommitExperiment", "EnableReplacementCommitExperiment"):
        if config.get("Retarget", key, fallback=None) != "0":
            raise ValueError(f"write switch must default to zero: {key}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--dependency-root", type=Path, required=True)
    parser.add_argument("--recipe-root", type=Path, required=True,
                        help="actual xmake-repo checkout used by the build")
    parser.add_argument("--spdlog-archive", type=Path, required=True)
    parser.add_argument("--dll", type=Path, required=True)
    parser.add_argument("--target-inventory", type=Path, required=True,
                        help="xmake show -t evidence from the successful build job")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    project = args.project.resolve()
    dep = args.dependency_root.resolve()
    recipe = args.recipe_root.resolve()
    revision = clean_revision(project)
    subprocess.run([sys.executable, str(project / "tools/research/check_repository_policy.py")],
                   cwd=project, check=True)
    roots = {
        "FERF": project,
        "commonlibf4": dep,
        "commonlib-shared": dep / "lib/commonlib-shared",
        "dearmoddingui-api": dep / "lib/dearmoddingui-api",
    }
    revisions = {"FERF": revision}
    archives: dict[str, bytes] = {}
    for name, root in roots.items():
        rev = clean_revision(root, PINS.get(name))
        revisions[name] = rev
        data = git_archive(root, rev)
        required = {"LICENSE", "xmake.lua"}
        if name in ("FERF", "commonlibf4", "commonlib-shared"):
            required.add("EXCEPTIONS")
        if name == "FERF":
            required.add("COPYRIGHT.md")
        require_members(data, required)
        archives[f"{name}.zip"] = data

    recipe_rev = clean_revision(recipe)
    recipe_path = "packages/s/spdlog/xmake.lua"
    recipe_text = git(recipe, "show", f"{recipe_rev}:{recipe_path}").decode("utf-8")
    if not re.search(r'add_versions\(\s*"v1\.16\.0"\s*,\s*"' + SPDLOG_SHA256 + r'"\s*\)', recipe_text):
        raise ValueError("actual spdlog recipe does not declare the expected source checksum")
    archives["xmake-spdlog-recipe.zip"] = git_archive(
        recipe, recipe_rev, "LICENSE.md", "packages/s/spdlog")
    require_members(archives["xmake-spdlog-recipe.zip"], {"LICENSE.md", recipe_path})
    spdlog = args.spdlog_archive.read_bytes()
    checked_spdlog(spdlog)
    archives["spdlog-v1.16.0.zip"] = spdlog
    dll = args.dll.read_bytes()
    check_dll(dll, revision)
    inventory = args.target_inventory.read_bytes()
    configured_links = check_inventory(inventory.decode("utf-8-sig"), revision)

    source_manifest = {
        "schema": 1,
        "sourceRevisions": revisions,
        "xmakeRecipeRevision": recipe_rev,
        "spdlog": {"version": SPDLOG_VERSION, "url": SPDLOG_URL, "sha256": SPDLOG_SHA256},
        "archives": {name: {"sha256": sha256(data), "bytes": len(data)}
                     for name, data in archives.items()},
        "configuredLinkInventory": configured_links,
        "targetInventorySha256": sha256(inventory),
        "configuredLinkInventoryValidated": True,
        "experimentalArtifactEligible": True,
    }
    release = version(project)
    if args.output.name != f"FERF-{release}-OG-Shadow-{revision[:8]}.zip":
        raise ValueError("candidate filename mismatch")
    build_manifest = {"version": release,
        "schema": 1, "commit": revision, "dllSha256": sha256(dll),
        "dllBytes": len(dll), "architecture": "AMD64 PE32+",
        "liveGameTested": False, "proxyWriteEligible": False,
        "experimentalArtifactEligible": True,
        "productionRelease": False,
    }
    ini = (project / "config/FERF.ini").read_text(encoding="utf-8")
    for name in ("EnableDispatcherHook", "EnableResetObserver", "EnableCapture",
                 "EnableRetargetExecutor", "EnableRetargetWrite", "QualifyResource", "AllowVerifiedCET"):
        if not re.search(r"(?m)^" + name + r"=0\s*$", ini):
            raise ValueError(f"default-off setting missing: {name}")

    shadow = (project / "config/FERF.Shinano-Shadow.ini").read_text(encoding="utf-8")
    check_write_defaults(ini)
    check_write_defaults(shadow)

    args.output.parent.mkdir(parents=True, exist_ok=True)
    if args.output.exists():
        raise FileExistsError(args.output)
    try:
        with zipfile.ZipFile(args.output, "x", compression=zipfile.ZIP_DEFLATED) as bundle:
            bundle.writestr("F4SE/Plugins/FERF.dll", dll)
            bundle.writestr("F4SE/Plugins/FERF/FERF.ini", ini)
            for relative, name in (
                ("LICENSE", "LICENSE"), ("EXCEPTIONS", "EXCEPTIONS"),
                ("COPYRIGHT.md", "COPYRIGHT.md"),
                *((path, path) for path in candidate_files(project)),
                ("tools/analysis/expression_asset.py", "tools/analysis/expression_asset.py"),
                ("tools/research/make_shinano_proxy_tri.py", "tools/research/make_shinano_proxy_tri.py"),
                ("docs/DISTRIBUTION.md", "docs/DISTRIBUTION.md"),
                ("docs/SOURCE-BUNDLE.md", "docs/SOURCE-BUNDLE.md"),
                ("config/FERF.Shinano-Shadow.ini", "experiment-configs/FERF.Shinano-Shadow.ini"),
                ("tools/analysis/trace_analyzer.py", "tools/trace_analyzer.py"),
                ("assets/data/native_channels.json", "tools/native_channels.json"),
            ):
                bundle.write(project / relative, name)
            bundle.writestr("build-identity.json", json.dumps(build_manifest, indent=2) + "\n")
            bundle.writestr("source/source-manifest.json", json.dumps(source_manifest, indent=2) + "\n")
            bundle.writestr("source/target-inventory.txt", inventory)
            for name, data in archives.items():
                bundle.writestr(f"source/{name}", data)
        archive_files(args.output.read_bytes())
    except BaseException:
        args.output.unlink(missing_ok=True)
        raise
    print(f"Experimental candidate: {args.output}; SHA256={sha256(args.output.read_bytes())}")
    print("Configured link inventory and corresponding source checked; no live game test.")


if __name__ == "__main__":
    main()
