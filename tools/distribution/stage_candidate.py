#!/usr/bin/env python3
"""Stage, but do not publish, an OG read-only FERF candidate and its source.

The dependency and spdlog recipe inputs must come from the actual build job.
This tool checks source identities and package integrity; it cannot prove by
itself which libraries the linker consumed. Review the job's target/package
inventory before making the staged candidate public.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess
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
            name = item.filename.rstrip("/")
            parts = PurePosixPath(name)
            if not name or "\\" in name or parts.is_absolute() or ".." in parts.parts or ":" in name:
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


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--dependency-root", type=Path, required=True)
    parser.add_argument("--recipe-root", type=Path, required=True,
                        help="actual xmake-repo checkout used by the build")
    parser.add_argument("--spdlog-archive", type=Path, required=True)
    parser.add_argument("--dll", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    project = args.project.resolve()
    dep = args.dependency_root.resolve()
    recipe = args.recipe_root.resolve()
    revision = clean_revision(project)
    subprocess.run(["python", str(project / "tools/research/check_repository_policy.py")],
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

    source_manifest = {
        "schema": 1,
        "sourceRevisions": revisions,
        "xmakeRecipeRevision": recipe_rev,
        "spdlog": {"version": SPDLOG_VERSION, "url": SPDLOG_URL, "sha256": SPDLOG_SHA256},
        "archives": {name: {"sha256": sha256(data), "bytes": len(data)}
                     for name, data in archives.items()},
        "linkInventoryVerified": False,
        "publicationApproved": False,
    }
    build_manifest = {
        "schema": 1, "commit": revision, "dllSha256": sha256(dll),
        "dllBytes": len(dll), "architecture": "AMD64 PE32+",
        "liveGameTested": False, "proxyWriteEligible": False,
        "publicationApproved": False,
    }
    ini = (project / "config/FERF.ini").read_text(encoding="utf-8")
    for name in ("EnableDispatcherHook", "EnableResetObserver", "EnableCapture",
                 "EnableRetargetExecutor", "EnableRetargetWrite", "QualifyResource", "AllowVerifiedCET"):
        if not re.search(r"(?m)^" + name + r"=0\s*$", ini):
            raise ValueError(f"default-off setting missing: {name}")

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
                ("docs/FERF-03C-R2.md", "docs/FERF-03C-R2.md"),
                ("docs/DISTRIBUTION.md", "docs/DISTRIBUTION.md"),
                ("tools/analysis/trace_analyzer.py", "tools/trace_analyzer.py"),
                ("assets/data/native_channels.json", "tools/native_channels.json"),
            ):
                bundle.write(project / relative, name)
            bundle.writestr("build-identity.json", json.dumps(build_manifest, indent=2) + "\n")
            bundle.writestr("source/source-manifest.json", json.dumps(source_manifest, indent=2) + "\n")
            for name, data in archives.items():
                bundle.writestr(f"source/{name}", data)
        archive_files(args.output.read_bytes())
    except BaseException:
        args.output.unlink(missing_ok=True)
        raise
    print(f"Staged only: {args.output}; SHA256={sha256(args.output.read_bytes())}")
    print("Review actual linker/package inventory before publication.")


if __name__ == "__main__":
    main()
