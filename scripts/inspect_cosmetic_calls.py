"""Read-only static check of the client-2000952 cosmetic call profile.

Requires pefile==2024.8.26 and capstone==5.0.7. Does not load DLLs or access a
running process. Source patterns and exact file identities are recorded together.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64


def inspect(client, sdl, source):
    data = client.read_bytes()
    pe = pefile.PE(data=data, fast_load=True)
    sdl_data = sdl.read_bytes()
    sdl_pe = pefile.PE(data=sdl_data, fast_load=True)
    if any(p.FILE_HEADER.Machine != 0x8664 for p in (pe, sdl_pe)):
        raise ValueError("Both inputs must be x64 PE images")
    directory = pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
    unwind = pe.get_data(directory.VirtualAddress, directory.Size)
    if len(unwind) != directory.Size or directory.Size % 12:
        raise ValueError("Invalid exception directory")
    entries = {start: end for start, end, _ in struct.iter_unpack("<III", unwind)}
    patterns = source.read_text(encoding="utf-8")
    report = {"format": "cs2overlay.cosmetic-calls.v1", "inputs": {}, "bindings": {}, "calls": {}}
    for label, file, content, image in [("client", client, data, pe), ("sdl", sdl, sdl_data, sdl_pe)]:
        report["inputs"][label] = {"path": str(file.resolve()), "sha256": hashlib.sha256(content).hexdigest().upper(),
            "timestamp": image.FILE_HEADER.TimeDateStamp, "image_size": image.OPTIONAL_HEADER.SizeOfImage}
    report["inputs"]["source"] = {"path": str(source.resolve()), "sha256": hashlib.sha256(source.read_bytes()).hexdigest().upper()}
    valid = (pe.FILE_HEADER.TimeDateStamp == 1796674819 and pe.OPTIONAL_HEADER.SizeOfImage == 43606016)
    for name in ("SetModel", "UpdateSubclass", "SetAttribute", "AllowRegeneration", "Regenerate", "UpdateGloves",
                 "SetDefaultGloves", "ShowsDefaultGloves", "SetWeaponBodygroup"):
        match = re.search(r"k" + name + r"Pattern\{([^}]+)\}", patterns, re.S)
        if not match:
            raise ValueError(f"Missing source pattern: {name}")
        values = [int(x.strip(), 0) for x in match[1].split(",")]
        pattern = b"".join(b"." if x == -1 else re.escape(bytes([x])) for x in values)
        found = []
        for section in pe.sections:
            if not section.Characteristics & 0x20000000:
                continue
            for hit in re.finditer(pattern, section.get_data()[:section.Misc_VirtualSize], re.S):
                rva = section.VirtualAddress + hit.start()
                found.append({"rva": rva, "function_entry": entries.get(rva, 0) > rva,
                              "first_unwind_end": entries.get(rva),
                              "bytes": pe.get_data(rva, len(values)).hex(" ")})
        report["bindings"][name] = found
        valid &= len(found) == 1 and found[0]["function_entry"]
    dis = Cs(CS_ARCH_X86, CS_MODE_64)
    base = pe.OPTIONAL_HEADER.ImageBase
    call_checks = (("native_subclass_rebuild", 0xB01699, 0x2089A0),
                   ("native_attribute_list_setter", 0x11A3200, 0x11A2E20),
                   ("material_clear_callsite", 0x829ECB, 0x14E90E0),
                   ("material_regenerate_callsite", 0x829ED5, 0x802230),
                   ("glove_visual_update_callsite", 0xC63AAB, 0xC608A0),
                   ("glove_default_query_callsite", 0xC6097E, 0x789210),
                   ("glove_default_fallback_callsite", 0xC6156D, 0x795F60),
                   ("glove_named_bodygroup_callsite", 0x7960C6, 0x9634E0),
                   ("weapon_named_bodygroup_model", 0x963588, 0x21C320),
                   ("weapon_named_bodygroup_lookup", 0x963598, 0x1773AF0),
                   ("weapon_named_bodygroup_commit", 0x9635A9, 0x963320))
    for name, site, destination in call_checks:
        instruction = next(dis.disasm(pe.get_data(site, 5), base + site), None)
        correct = (instruction is not None and instruction.mnemonic == "call" and instruction.size == 5 and
                   site + 5 + struct.unpack("<i", instruction.bytes[1:])[0] == destination and destination in entries)
        report["calls"][name] = {"site_rva": site, "target_rva": destination, "valid": correct,
                                 "instruction": f"{instruction.mnemonic} {instruction.op_str}" if instruction else None}
        valid &= correct
    sdl_pe.parse_data_directories(directories=[0])
    exports = {}
    for name in (b"SDL_RunOnMainThread", b"SDL_IsMainThread"):
        symbols = [s for s in sdl_pe.DIRECTORY_ENTRY_EXPORT.symbols if s.name == name]
        good = len(symbols) == 1 and not symbols[0].forwarder
        if good:
            section = sdl_pe.get_section_by_rva(symbols[0].address)
            good = section is not None and bool(section.Characteristics & 0x20000000)
        exports[name.decode()] = {"rva": symbols[0].address if len(symbols) == 1 else None, "valid": good}
        valid &= good
    report["sdl_exports"] = exports
    name_rvas = re.search(r"kAttributeNameRvas\{([^}]+)\}", patterns)[1]
    name_rvas = [int(x.strip(), 0) for x in name_rvas.split(",")]
    names = ("set item texture prefab", "set item texture seed", "set item texture wear", "kill eater", "kill eater score type")
    report["attribute_names"] = []
    if len(name_rvas) != len(names):
        raise ValueError("Invalid attribute-name profile")
    for name, rva in zip(names, name_rvas):
        good = pe.get_data(rva, len(name) + 1) == name.encode() + b"\0"
        report["attribute_names"].append({"name": name, "rva": rva, "valid": good})
        valid &= good
    report["static_check"] = "passed" if valid else "failed"
    report["runtime_observation"] = "not run"
    report["limit"] = "Static identities/call sites only; does not establish game acceptance or render-phase synchronization"
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        root = args.game.resolve(strict=True)
        output = args.output.resolve()
        if output.is_relative_to(root):
            raise ValueError("Output must be outside the game installation")
        source = Path(__file__).resolve().parents[1] / "src/features/skins/knife_model.cpp"
        if output == source:
            raise ValueError("Output cannot overwrite source")
        report = inspect(root / "game/csgo/bin/win64/client.dll", root / "game/bin/win64/SDL3.dll", source)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        for name, found in report["bindings"].items():
            print(name, [(hex(x["rva"]), x["function_entry"]) for x in found])
        print("Static check:", report["static_check"], "Report:", output)
        return 0 if report["static_check"] == "passed" else 1
    except (OSError, ValueError, AttributeError, pefile.PEFormatError) as error:
        print(f"Inspection failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
