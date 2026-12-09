#!/usr/bin/env python3
"""Extract the native 54-channel FaceGen name table from OG and AE.

The table itself lives in a zero-initialized .data region and is populated at
startup by a dedicated initializer. The names are therefore recovered from the
initializer's RIP-relative LEA operands, not from the destination table bytes.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from capstone import CS_ARCH_X86, CS_MODE_64, Cs
from capstone.x86 import X86_OP_MEM, X86_REG_RIP

from pe_probe import describe, load_pe, read_cstring_rva, read_rva

CHANNEL_COUNT = 54
TABLE_STRIDE = 0x10


def extract(
    exe: Path, initializer_rva: int, expected_table_rva: int
) -> dict[str, object]:
    pe = load_pe(exe)
    image_base = pe.OPTIONAL_HEADER.ImageBase
    blob = read_rva(pe, initializer_rva, 0x2000)
    if blob is None:
        raise SystemExit(f"initializer RVA {initializer_rva:#x} is not file-backed")

    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = True
    pending_name: dict[str, object] | None = None
    channels: list[dict[str, object]] = []

    for instruction in md.disasm(blob, image_base + initializer_rva):
        if instruction.mnemonic == "ret" or instruction.mnemonic.startswith("j"):
            break
        if instruction.mnemonic != "lea" or len(instruction.operands) != 2:
            continue
        destination, source = instruction.operands
        if source.type != X86_OP_MEM or source.mem.base != X86_REG_RIP:
            continue
        target = instruction.address + instruction.size + source.mem.disp
        target_rva = target - image_base

        if instruction.reg_name(destination.reg) in ("rdx", "edx"):
            text = read_cstring_rva(pe, target_rva, 128)
            if not text:
                raise SystemExit(
                    f"LEA rdx at {instruction.address:#x} does not point to a string"
                )
            pending_name = {
                "name": text,
                "name_rva": target_rva,
                "initializer_instruction_rva": instruction.address - image_base,
            }
            continue

        if instruction.reg_name(destination.reg) in ("rcx", "ecx"):
            if pending_name is None:
                continue
            channels.append(
                {
                    "index": len(channels),
                    "canonical_name": pending_name["name"],
                    "name_rva": pending_name["name_rva"],
                    "table_record_rva": target_rva,
                    "initializer_instruction_rva": pending_name[
                        "initializer_instruction_rva"
                    ],
                }
            )
            pending_name = None
            if len(channels) == CHANNEL_COUNT:
                break

    if len(channels) != CHANNEL_COUNT:
        raise SystemExit(f"extracted {len(channels)} channels, expected {CHANNEL_COUNT}")

    for expected_index, channel in enumerate(channels):
        expected = expected_table_rva + expected_index * TABLE_STRIDE
        if channel["table_record_rva"] != expected:
            raise SystemExit(
                f"channel {expected_index} table record is "
                f"{channel['table_record_rva']:#x}, expected {expected:#x}"
            )
    if len({channel["canonical_name"] for channel in channels}) != CHANNEL_COUNT:
        raise SystemExit("duplicate channel names were extracted")

    info = describe(exe, pe)
    return {
        "binary": {
            "name": exe.name,
            "sha256": info["sha256"],
            "size": info["size"],
            "version": info["version"].get("FileVersion"),
            "image_base": info["image_base"],
        },
        "initializer_rva": hex(initializer_rva),
        "table_rva": hex(expected_table_rva),
        "table_stride": hex(TABLE_STRIDE),
        "channel_count": CHANNEL_COUNT,
        "channels": channels,
    }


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
    parser.add_argument("--og-initializer", type=lambda value: int(value, 0), default=0x2A53B20)
    parser.add_argument("--og-table", type=lambda value: int(value, 0), default=0x5A00F00)
    parser.add_argument("--ae-initializer", type=lambda value: int(value, 0), default=0x1074C0)
    parser.add_argument("--ae-table", type=lambda value: int(value, 0), default=0x3216E10)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()

    og = extract(args.og, args.og_initializer, args.og_table)
    ae = extract(args.ae, args.ae_initializer, args.ae_table)

    og_names = [channel["canonical_name"] for channel in og["channels"]]
    ae_names = [channel["canonical_name"] for channel in ae["channels"]]
    if og_names != ae_names:
        mismatch = [
            index
            for index, (left, right) in enumerate(zip(og_names, ae_names))
            if left != right
        ]
        raise SystemExit(f"OG/AE channel order mismatch at indices {mismatch}")

    result = {
        "schema_version": 1,
        "canonical_source": "Fallout4.exe fixed animation-name initializer",
        "evidence": "VERIFIED_STATIC",
        "channel_count": CHANNEL_COUNT,
        "names": og_names,
        "runtimes": {
            "og-1.10.163-public-ip-igkbdpzu": og,
            "ae-1.11.240-public-ip-pdocvpmd": ae,
        },
    }

    output = args.output or Path(__file__).resolve().parents[2] / "assets/data/native_channels.json"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {output} ({len(og_names)} channels, OG == AE)")
    for index, name in enumerate(og_names):
        print(f"{index:>2} {name}")


if __name__ == "__main__":
    main()
