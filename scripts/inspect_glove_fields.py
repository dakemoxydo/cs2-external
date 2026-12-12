"""Read-only glove schema and refresh-flag inspection of an on-disk x64 client.

Requires pefile==2024.8.26 and capstone==5.0.7. Does not load the image, attach
to a process, change game files or publish runtime offsets. Instruction decoding
starts at PE exception-directory function boundaries, not at arbitrary hits.
"""
import argparse
from bisect import bisect_right
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from capstone.x86_const import X86_OP_MEM
import pefile

from inspect_skin_schema import Image

EXPECTED = {
    "C_CSPlayerPawn": {"m_EconGloves": 0x17A0, "m_bNeedToReApplyGloves": 0x179D},
    "C_EconItemView": {"m_iItemDefinitionIndex": 0x1BA, "m_iEntityQuality": 0x1BC,
        "m_iItemIDHigh": 0x1D0, "m_iItemIDLow": 0x1D4, "m_bInitialized": 0x1E8},
}
PROFILE_SHA256 = "1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373"


def inspect(data):
    image = Image(data)
    fields = {}
    for name, requested in EXPECTED.items():
        candidates = image.records(name)
        if len(candidates) != 1:
            raise ValueError(f"Expected one schema record for {name}, got {len(candidates)}")
        fields[name] = {field: candidates[0]["fields"][field] for field in requested}
    directory = image.pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
    raw = data[image.offset(directory.VirtualAddress, directory.Size):][:directory.Size]
    if not raw or len(raw) != directory.Size or directory.Size % 12:
        raise ValueError("Invalid exception directory")
    functions = [(start, end) for start, end, _ in struct.iter_unpack("<III", raw)]
    if functions != sorted(functions) or any(start >= end for start, end in functions):
        raise ValueError("Unordered or invalid function ranges")
    starts = [start for start, _ in functions]
    refresh = fields["C_CSPlayerPawn"]["m_bNeedToReApplyGloves"]["offset"]
    candidates = set()
    for section in image.pe.sections:
        if section.Characteristics & 0x20000000:
            code = section.get_data()[:section.Misc_VirtualSize]
            for hit in re.finditer(re.escape(struct.pack("<i", refresh)), code):
                rva = section.VirtualAddress + hit.start()
                index = bisect_right(starts, rva) - 1
                if index >= 0 and rva < functions[index][1]:
                    candidates.add(functions[index])
    dis = Cs(CS_ARCH_X86, CS_MODE_64)
    dis.detail = True
    references = []
    for start, end in sorted(candidates):
        if end - start > 0x20000:
            raise ValueError("Candidate exceeds bounded function size")
        offset = image.offset(start, end - start)
        instructions = list(dis.disasm(data[offset:offset + end - start], image.base + start))
        for n, instruction in enumerate(instructions):
            if not any(op.type == X86_OP_MEM and op.mem.disp == refresh for op in instruction.operands):
                continue
            references.append({"function_rva": hex(start), "instruction_rva": hex(instruction.address - image.base),
                "instruction": f"{instruction.mnemonic} {instruction.op_str}",
                "context": [f"{i.address - image.base:08X}: {i.mnemonic} {i.op_str}"
                            for i in instructions[max(0, n - 6):n + 9]]})
    sha = hashlib.sha256(data).hexdigest().upper()
    matched = sha == PROFILE_SHA256 and all(fields[cls][name]["offset"] == value
        for cls, members in EXPECTED.items() for name, value in members.items())
    # These are static references, not an assertion that the refresh ran in CS2.
    has_read = any(ref["instruction"].startswith("cmp ") for ref in references)
    has_write = any(ref["instruction"].startswith("mov byte ptr ") for ref in references)
    # Private visual-state contract recovered in the same client. Decode from
    # unwind boundaries and require the observed instructions byte-for-byte.
    visual_checks = (
        ("constructor_handle", 0xC5A84D, "c7 87 f8 15 00 00 ff ff ff ff"),
        ("constructor_owner", 0xC5A8F4, "48 89 bf a8 16 00 00"),
        ("update_argument", 0xC63AA4, "48 8d 8b f8 15 00 00"),
        ("update_owner_read", 0xC608B5, "4c 8b b1 b0 00 00 00"),
        ("update_handle_commit", 0xC610D5, "41 89 37"),
    )
    visual = {"state_offset": 0x15F8, "owner_offset": 0xB0, "instructions": {}}
    for label, site, expected in visual_checks:
        index = bisect_right(starts, site) - 1
        instruction = None
        if index >= 0 and site < functions[index][1]:
            start, end = functions[index]
            instruction = next((i for i in dis.disasm(image.pe.get_data(start, end-start), image.base+start)
                                if i.address-image.base == site), None)
        good = instruction is not None and bytes(instruction.bytes) == bytes.fromhex(expected)
        visual["instructions"][label] = {"instruction_rva": hex(site), "valid": good,
            "instruction": f"{instruction.mnemonic} {instruction.op_str}" if instruction else None}
        matched &= good
    return {"format": "cs2overlay.glove-fields.v1", "observed_utc": datetime.now(timezone.utc).isoformat(),
        "sha256": sha, "timestamp": image.pe.FILE_HEADER.TimeDateStamp,
        "image_size": image.pe.OPTIONAL_HEADER.SizeOfImage, "fields": fields, "references": references,
        "visual_contract": visual,
        "static_check": "passed" if matched and has_read and has_write else "failed",
        "runtime_observation": "not run",
        "limits": ["Schema offsets are relative to the named object, instruction addresses are image RVAs",
            "Static reads/writes do not prove resource readiness, glove rendering or server acceptance"]}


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
        output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(f"Static glove field check: {report['static_check']}; references: {len(report['references'])}; {output}")
        return 0 if report["static_check"] == "passed" else 1
    except (OSError, ValueError, KeyError, struct.error, pefile.PEFormatError) as error:
        print(f"Glove inspection failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
