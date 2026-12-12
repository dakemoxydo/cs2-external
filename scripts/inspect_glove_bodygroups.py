"""Read-only evidence for client-2000952 native default-glove bodygroups.

Requires pefile==2024.8.26 and capstone==5.0.7. Never loads the DLL or opens
a process. Decoding starts at exception-directory entries in the exact image;
logical windows can include contiguous chained unwind fragments.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import struct
import sys

import capstone
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
from capstone.x86_const import X86_OP_MEM, X86_OP_IMM, X86_REG_RIP
import pefile

from inspect_skin_schema import Image

PROFILE_SHA256 = "1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373"


def inspect(data):
    image = Image(data)
    digest = hashlib.sha256(data).hexdigest().upper()
    if digest != PROFILE_SHA256:
        raise ValueError("Unsupported client SHA-256; private bodygroup values require fresh reconstruction")
    directory = image.pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
    ranges = list(struct.iter_unpack("<III", image.pe.get_data(directory.VirtualAddress, directory.Size)))
    starts = {start for start, _, _ in ranges}
    dis = Cs(CS_ARCH_X86, CS_MODE_64)
    dis.detail = True
    decoded = {}
    functions = {}
    for label, start, end in (
        ("set_default_gloves", 0x795F60, 0x7960DB),
        ("shows_default_gloves", 0x789210, 0x7892CD),
        ("set_named_bodygroup", 0x9634E0, 0x96356B),
        ("native_glove_updater", 0xC608A0, 0xC615CD),
        ("first_default_initializer", 0x8E9D0, 0x8EA00),
        ("first_hidden_initializer", 0x8EA00, 0x8EA30),
        ("third_default_initializer", 0x8EA30, 0x8EA60),
        ("third_hidden_initializer", 0x8EA60, 0x8EA90),
    ):
        if start not in starts:
            raise ValueError(f"Not an unwind entry: {start:#x}")
        code = data[image.offset(start, end-start):][:end-start]
        instructions = list(dis.disasm(code, image.base+start))
        if sum(i.size for i in instructions) != len(code) or instructions[-1].mnemonic != "ret":
            raise ValueError(f"Incomplete logical function decoding: {label}")
        for i in instructions:
            decoded[i.address-image.base] = i
        functions[label] = {"rva": hex(start), "end_rva": hex(end),
            "unwind_ranges": [[hex(a), hex(b)] for a, b, _ in ranges if start <= a < end],
            "disassembly": [f"{i.address-image.base:08X}: {i.mnemonic} {i.op_str}" for i in instructions]}

    checks = []

    def check(label, site, mnemonic, target=None):
        i = decoded.get(site)
        good = i is not None and i.mnemonic == mnemonic
        targets = []
        if good:
            for operand in i.operands:
                if operand.type == X86_OP_MEM and operand.mem.base == X86_REG_RIP:
                    targets.append(i.address+i.size+operand.mem.disp-image.base)
                elif operand.type == X86_OP_IMM:
                    targets.append(operand.imm-image.base)
        good = good and (target is None or target in targets)
        checks.append({"label": label, "instruction_rva": hex(site), "target_rva": hex(target) if target is not None else None,
            "valid": good, "instruction": f"{i.mnemonic} {i.op_str}" if i else None})

    choices = (
        ("firstperson_default", 0x1BB78E8, 0x8E9D6, 0x8E9F3, 0x24B7C60),
        ("firstperson_hide_default_gloves", 0x1BB7958, 0x8EA06, 0x8EA23, 0x24B7C70),
        ("thirdperson_default", 0x1BB78B0, 0x8EA36, 0x8EA53, 0x24B7C90),
        ("thirdperson_hide_default_gloves", 0x1BB78C8, 0x8EA66, 0x8EA83, 0x24B7C80),
    )
    names = []
    for name, rva, lea, store, global_name in choices:
        actual = image.pe.get_data(rva, len(name)+1)
        good = actual == name.encode()+b"\0"
        names.append({"name": name, "string_rva": hex(rva), "name_pointer_global_rva": hex(global_name), "valid": good})
        check(name+"_literal", lea, "lea", rva)
        check(name+"_initialized_global", store, "mov", global_name)

    check("bool_argument_in_bl", 0x795F7B, "movzx")
    check("bool_test", 0x795F9F, "test")
    check("false_branch", 0x795FA8, "je", 0x796031)
    check("false_third_default", 0x796031, "mov", 0x24B7C90)
    check("false_third_query", 0x796052, "call", 0x93F5D0)
    check("false_third_hidden", 0x796065, "mov", 0x24B7C80)
    check("false_first_default", 0x796074, "mov", 0x24B7C60)
    check("false_first_query", 0x796095, "call", 0x93F5D0)
    check("false_first_hidden", 0x79609E, "mov", 0x24B7C70)
    check("named_bodygroup_commit", 0x7960C6, "call", 0x9634E0)
    check("native_default_gate", 0xC6097E, "call", 0x789210)
    check("gate_third_default", 0x789236, "mov", 0x24B7C90)
    check("gate_first_default", 0x789279, "mov", 0x24B7C60)
    check("resource_failure_restores_defaults", 0xC6156D, "call", 0x795F60)
    token = image.read(0x2211D00, "<I")
    valid = token == 0x3C74EB85 and all(row["valid"] for row in checks+names)
    return {"format": "cs2overlay.glove-bodygroups.v1", "observed_utc": datetime.now(timezone.utc).isoformat(),
        "sha256": digest, "timestamp": image.pe.FILE_HEADER.TimeDateStamp, "image_size": image.pe.OPTIONAL_HEADER.SizeOfImage,
        "tools": {"pefile": pefile.__version__, "capstone": capstone.__version__},
        "bodygroup_token": {"rva": "0x2211D00", "value": hex(token), "name": "first_or_third_person"},
        "choice_initializers": names, "checks": checks, "functions": functions,
        "static_check": "passed" if valid else "failed", "runtime_observation": "not run",
        "limits": ["Native instruction/name contracts only; no DLL execution or game acceptance",
            "false hides the current model's default gloves; native resource failure can restore them"]}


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
        print(f"Native glove bodygroups: {report['static_check']}; {len(report['checks'])} instruction checks; {output}")
        return 0 if report["static_check"] == "passed" else 1
    except (OSError, ValueError, KeyError, struct.error, pefile.PEFormatError) as error:
        print(f"Glove bodygroup inspection failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
