#!/usr/bin/env python3
"""Small, reproducible PE inspection helper for FERF runtime research.

This tool never writes to the inspected executable. It resolves RVAs through
the section table, so it works for both file-backed and zero-filled image
regions (the latter are reported as unavailable).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

import pefile
from capstone import CS_ARCH_X86, CS_MODE_64, Cs
from capstone.x86 import X86_OP_MEM, X86_REG_RIP


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def rva_to_offset(pe: pefile.PE, rva: int) -> int | None:
    for section in pe.sections:
        start = section.VirtualAddress
        virtual_size = max(section.Misc_VirtualSize, section.SizeOfRawData)
        if start <= rva < start + virtual_size:
            delta = rva - start
            if delta >= section.SizeOfRawData:
                return None
            return section.PointerToRawData + delta
    if rva < pe.OPTIONAL_HEADER.SizeOfHeaders:
        return rva
    return None


def read_rva(pe: pefile.PE, rva: int, size: int) -> bytes | None:
    offset = rva_to_offset(pe, rva)
    if offset is None:
        return None
    with open(pe.__path__, "rb") as stream:
        stream.seek(offset)
        return stream.read(size)


def read_cstring_rva(pe: pefile.PE, rva: int, limit: int = 512) -> str | None:
    offset = rva_to_offset(pe, rva)
    if offset is None:
        return None
    with open(pe.__path__, "rb") as stream:
        stream.seek(offset)
        data = stream.read(limit)
    end = data.find(b"\x00")
    if end < 0:
        return None
    return data[:end].decode("utf-8", errors="replace")


def version_strings(pe: pefile.PE) -> dict[str, str]:
    result: dict[str, str] = {}
    if not hasattr(pe, "FileInfo"):
        return result
    for group in pe.FileInfo:
        entries = group if isinstance(group, list) else [group]
        for entry in entries:
            if getattr(entry, "Key", b"") != b"StringFileInfo":
                continue
            for table in entry.StringTable:
                for key, value in table.entries.items():
                    result[key.decode("utf-8", errors="replace")] = value.decode(
                        "utf-8", errors="replace"
                    )
    return result


def load_pe(path: Path) -> pefile.PE:
    pe = pefile.PE(str(path), fast_load=True)
    pe.__path__ = str(path)
    pe.parse_data_directories(
        directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]]
    )
    return pe


def describe(path: Path, pe: pefile.PE | None = None) -> dict[str, object]:
    if pe is None:
        pe = load_pe(path)
    sections = []
    raw = path.read_bytes()
    for section in pe.sections:
        section_raw = raw[
            section.PointerToRawData : section.PointerToRawData + section.SizeOfRawData
        ]
        sections.append(
            {
                "name": section.Name.rstrip(b"\x00").decode("ascii", errors="replace"),
                "rva": hex(section.VirtualAddress),
                "virtual_size": hex(section.Misc_VirtualSize),
                "raw_size": hex(section.SizeOfRawData),
                "raw_offset": hex(section.PointerToRawData),
                "characteristics": hex(section.Characteristics),
                "raw_sha256": hashlib.sha256(section_raw).hexdigest(),
            }
        )
    return {
        "path": str(path),
        "size": path.stat().st_size,
        "sha256": sha256(path),
        "machine": hex(pe.FILE_HEADER.Machine),
        "timestamp": hex(pe.FILE_HEADER.TimeDateStamp),
        "image_base": hex(pe.OPTIONAL_HEADER.ImageBase),
        "entry_point_rva": hex(pe.OPTIONAL_HEADER.AddressOfEntryPoint),
        "size_of_image": hex(pe.OPTIONAL_HEADER.SizeOfImage),
        "subsystem": pe.OPTIONAL_HEADER.Subsystem,
        "version": version_strings(pe),
        "sections": sections,
    }


def disassemble(
    pe: pefile.PE, rva: int, count: int, image_base: int
) -> list[dict[str, object]]:
    data = read_rva(pe, rva, count * 16)
    if data is None:
        raise SystemExit(f"RVA {rva:#x} is not file-backed in {pe.__path__}")
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = True
    result: list[dict[str, object]] = []
    for instruction in md.disasm(data, image_base + rva):
        record: dict[str, object] = {
            "address": hex(instruction.address),
            "rva": hex(instruction.address - image_base),
            "bytes": instruction.bytes.hex(),
            "mnemonic": instruction.mnemonic,
            "op_str": instruction.op_str,
        }
        for operand in instruction.operands:
            if operand.type != X86_OP_MEM or operand.mem.base != X86_REG_RIP:
                continue
            target = instruction.address + instruction.size + operand.mem.disp
            target_rva = target - image_base
            record["rip_target"] = hex(target)
            record["rip_target_rva"] = hex(target_rva)
            text = read_cstring_rva(pe, target_rva, 128)
            if text:
                record["rip_target_string"] = text
        result.append(record)
        if len(result) >= count:
            break
    return result


def dump_words(pe: pefile.PE, rva: int, count: int, width: int) -> list[str]:
    size = count * width
    data = read_rva(pe, rva, size)
    if data is None:
        raise SystemExit(f"RVA {rva:#x} is not file-backed in {pe.__path__}")
    fmt = "<Q" if width == 8 else "<I"
    return [hex(struct.unpack_from(fmt, data, i * width)[0]) for i in range(count)]


def dump_string_pointer_table(
    pe: pefile.PE, rva: int, count: int, stride: int
) -> list[dict[str, object]]:
    data = read_rva(pe, rva, count * stride)
    if data is None:
        raise SystemExit(f"RVA {rva:#x} is not file-backed in {pe.__path__}")
    result: list[dict[str, object]] = []
    for index in range(count):
        record = data[index * stride : (index + 1) * stride]
        pointer = struct.unpack_from("<Q", record, 0)[0]
        text = read_cstring_rva(pe, pointer - pe.OPTIONAL_HEADER.ImageBase)
        result.append(
            {
                "index": index,
                "record": record.hex(),
                "pointer": hex(pointer),
                "text": text,
            }
        )
    return result


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("exe", type=Path)
    parser.add_argument("--describe", action="store_true")
    parser.add_argument("--rva", type=lambda value: int(value, 0))
    parser.add_argument("--count", type=int, default=54)
    parser.add_argument("--stride", type=lambda value: int(value, 0), default=0x10)
    parser.add_argument("--width", type=int, choices=(4, 8), default=8)
    parser.add_argument(
        "--mode", choices=("bytes", "words", "strings", "floats"), default="strings"
    )
    parser.add_argument("--disasm", type=int)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()

    pe = load_pe(args.exe)
    output: dict[str, object] = {"describe": describe(args.exe, pe)}

    if args.disasm is not None and args.rva is not None:
        output["disassembly"] = disassemble(
            pe, args.rva, args.disasm, pe.OPTIONAL_HEADER.ImageBase
        )

    if args.rva is not None and args.disasm is None:
        if args.mode == "strings":
            output["table"] = dump_string_pointer_table(
                pe, args.rva, args.count, args.stride
            )
        elif args.mode == "words":
            output["words"] = dump_words(pe, args.rva, args.count, args.width)
        elif args.mode == "floats":
            data = read_rva(pe, args.rva, args.count * 4)
            if data is None:
                raise SystemExit(f"RVA {args.rva:#x} is not file-backed")
            output["floats"] = [
                struct.unpack_from("<f", data, index * 4)[0] for index in range(args.count)
            ]
        else:
            data = read_rva(pe, args.rva, args.count * args.stride)
            output["bytes"] = None if data is None else data.hex()

    if args.json:
        print(json.dumps(output, indent=2))
        return

    info = output["describe"]
    print(f"path: {info['path']}")
    print(f"size: {info['size']}")
    print(f"sha256: {info['sha256']}")
    print(f"version: {info['version']}")
    print(f"image_base: {info['image_base']}")
    print("sections:")
    for section in info["sections"]:
        print(
            f"  {section['name']:8s} rva={section['rva']:>10s} "
            f"vsize={section['virtual_size']:>10s} raw={section['raw_size']:>10s}"
        )
    if "table" in output:
        for record in output["table"]:
            print(f"{record['index']:>2}: {record['pointer']} {record['text']}")
    if "words" in output:
        print(output["words"])
    if "floats" in output:
        print(output["floats"])
    if "bytes" in output and output["bytes"]:
        print(output["bytes"])
    if "disassembly" in output:
        for instruction in output["disassembly"]:
            extra = ""
            if "rip_target_string" in instruction:
                extra = f"  ; {instruction['rip_target_string']!r}"
            elif "rip_target" in instruction:
                extra = f"  ; {instruction['rip_target']}"
            print(
                f"{instruction['rva']:>10s}  {instruction['mnemonic']:8s} "
                f"{instruction['op_str']}{extra}"
            )


if __name__ == "__main__":
    main()
