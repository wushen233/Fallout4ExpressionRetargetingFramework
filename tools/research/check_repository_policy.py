#!/usr/bin/env python3
"""Reject game binaries, reference archives, and oversized files in the repo."""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

FORBIDDEN_SUFFIXES = {
    ".exe",
    ".dll",
    ".zip",
    ".7z",
    ".rar",
    ".tri",
    ".nif",
    ".ba2",
    ".bsa",
    ".bin",
    ".pdb",
}
MAX_FILE_BYTES = 2 * 1024 * 1024


def tracked_files() -> list[Path]:
    output = subprocess.check_output(["git", "ls-files"], text=True)
    return [Path(line) for line in output.splitlines() if line]


def main() -> int:
    violations: list[str] = []
    for path in tracked_files():
        if path.parts and path.parts[0] == "research-local":
            violations.append(f"tracked research-local path: {path}")
            continue
        if path.suffix.lower() in FORBIDDEN_SUFFIXES:
            violations.append(f"forbidden tracked binary/archive: {path}")
            continue
        if path.is_file() and path.stat().st_size > MAX_FILE_BYTES:
            violations.append(f"tracked file exceeds {MAX_FILE_BYTES} bytes: {path}")
    if violations:
        for violation in violations:
            print(f"ERROR: {violation}", file=sys.stderr)
        return 1
    print(f"repository policy: {len(tracked_files())} tracked files, no violations")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
