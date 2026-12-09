#!/usr/bin/env python3
"""Build the local FERF binary-identity manifest.

The manifest is written outside the public repository by default. It contains
only hashes, PE metadata, section hashes, and the already-published channel
catalog evidence; it never embeds game bytes.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from extract_channels import extract
from pe_probe import describe


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--og",
        type=Path,
        default=Path(
            r"E:\Workspaces\FO4\projects\DualWieldFramework\build\ghidra\input"
            r"\Fallout4-1.10.163.exe"
        ),
    )
    parser.add_argument(
        "--ae",
        type=Path,
        default=Path(r"D:\UserData\Downloads\Fallout4 (1).exe"),
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path(r"research-local/manifests/binary-identity.json"),
    )
    args = parser.parse_args()

    og = extract(args.og, 0x2A53B20, 0x5A00F00)
    ae = extract(args.ae, 0x1074C0, 0x3216E10)
    output = {
        "schema_version": 1,
        "runtime_identity": {
            "og-1.10.163": {
                "pe": describe(args.og),
                "channels": og,
            },
            "ae-1.11.240": {
                "pe": describe(args.ae),
                "channels": ae,
            },
        },
        "comparison": {
            "channel_names_identical": [
                item["canonical_name"] for item in og["channels"]
            ]
            == [item["canonical_name"] for item in ae["channels"]],
            "og_channel_count": og["channel_count"],
            "ae_channel_count": ae["channel_count"],
        },
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(output, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {args.output}")


if __name__ == "__main__":
    main()
