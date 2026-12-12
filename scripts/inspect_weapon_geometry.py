"""Read-only exact-client weapon/HUD bodygroup and mesh-layout evidence.

Requires pefile==2024.8.26, capstone==5.0.7. No process access or DLL loading.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import struct
import sys

from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from capstone.x86_const import X86_OP_MEM
import pefile
from inspect_skin_schema import Image

PROFILE_SHA256 = "1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373"


def inspect(data):
    digest = hashlib.sha256(data).hexdigest().upper()
    if digest != PROFILE_SHA256:
        raise ValueError("Unsupported client SHA-256; reconstruct weapon geometry for the new build")
    image = Image(data)
    fields = {}
    for cls, name, expected in (("C_BaseEntity", "m_pGameSceneNode", 0x330),
                                ("CSkeletonInstance", "m_modelState", 0x140),
                                ("CModelState", "m_MeshGroupMask", 0x208)):
        records = image.records(cls)
        if len(records) != 1:
            raise ValueError(f"Expected a unique schema record for {cls}")
        field = records[0]["fields"][name]
        if field["offset"] != expected:
            raise ValueError(f"Unexpected schema value for {cls}::{name}")
        fields[cls+"::"+name] = field
    directory = image.pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
    ranges = list(struct.iter_unpack("<III", image.pe.get_data(directory.VirtualAddress, directory.Size)))
    starts = {a for a, _, _ in ranges}
    dis = Cs(CS_ARCH_X86, CS_MODE_64)
    dis.detail = True
    functions, instructions = {}, {}
    for label, start, end in (("named_bodygroup", 0x963570, 0x9635BE),
                               ("weapon_hud_recreation", 0x81FF10, 0x820090)):
        if start not in starts:
            raise ValueError("Missing native unwind entry")
        code = image.pe.get_data(start, end-start)
        decoded = list(dis.disasm(code, image.base+start))
        if sum(i.size for i in decoded) != len(code) or decoded[-1].mnemonic not in ("ret", "jmp"):
            raise ValueError(f"Incomplete native instruction decoding: {label}")
        instructions.update({i.address-image.base: i for i in decoded})
        functions[label] = {"rva": hex(start), "end_rva": hex(end),
            "disassembly": [f"{i.address-image.base:08X}: {i.mnemonic} {i.op_str}" for i in decoded]}
    handle_reads = []
    for site in (0x81FF25, 0x82001E):
        i = instructions[site]
        good = i.mnemonic == "mov" and any(op.type == X86_OP_MEM and op.mem.disp == 0x1990 for op in i.operands)
        handle_reads.append({"instruction_rva": hex(site), "valid": good,
            "instruction": f"{i.mnemonic} {i.op_str}"})
    calls = []
    for site, target in ((0x963588, 0x21C320), (0x963598, 0x1773AF0), (0x9635A9, 0x963320)):
        i = instructions[site]
        good = i.mnemonic == "call" and i.size == 5 and site+5+struct.unpack("<i", i.bytes[1:])[0] == target
        calls.append({"instruction_rva": hex(site), "target_rva": hex(target), "valid": good})
    good = all(x["valid"] for x in handle_reads+calls)
    return {"schema": "cs2overlay.weapon-geometry.v1", "observed_utc": datetime.now(timezone.utc).isoformat(),
        "sha256": digest, "timestamp": image.pe.FILE_HEADER.TimeDateStamp,
        "image_size": image.pe.OPTIONAL_HEADER.SizeOfImage, "fields": fields,
        "weapon_hud_handle_offset": "0x1990", "handle_reads": handle_reads, "bodygroup_calls": calls,
        "functions": functions, "static_check": "passed" if good else "failed",
        "runtime_observation": "not run", "limits": "Native static contracts only; no live UV/material acceptance"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        client = args.client.resolve(strict=True)
        output = args.output.resolve()
        if output == client or output.is_relative_to(client.parents[3]):
            raise ValueError("Output must be outside the game installation")
        report = inspect(client.read_bytes())
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2)+"\n", encoding="utf-8")
        print(f"Weapon geometry: {report['static_check']}; {output}")
        return 0 if report["static_check"] == "passed" else 1
    except (OSError, ValueError, KeyError, struct.error, pefile.PEFormatError) as error:
        print(f"Weapon geometry inspection failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
