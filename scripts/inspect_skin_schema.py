"""Inspect named skin-related schema records in an on-disk x64 PE, read-only.

This is a bounded static record inspector, not a live dumper or a runtime ABI
verifier. It never loads a DLL, opens a process, or updates runtime offset caches.
Requires pefile (tested with 2024.8.26). See docs/skins-2000952.md.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

import pefile


CLASSES = (
    "CEconItemAttribute", "CAttributeList", "C_EconItemView", "C_AttributeContainer",
    "C_EconEntity", "C_BasePlayerPawn", "CPlayer_WeaponServices", "C_BaseEntity",
    "CEntityIdentity", "C_CSPlayerPawn", "C_CSWeaponBase", "C_CSGOViewModel",
)
# Candidate record layouts, not offsets in live game objects. The first is
# observed in client 2000952; the second is a historical analyzer hypothesis.
RECORD_LAYOUTS = ((0x20, 0x24, 0x30), (0x18, 0x1C, 0x28))


class Image:
    def __init__(self, data):
        self.data = data
        self.pe = pefile.PE(data=data, fast_load=True)
        if self.pe.FILE_HEADER.Machine != 0x8664 or self.pe.OPTIONAL_HEADER.Magic != 0x20B:
            raise ValueError("An x64 PE32+ input is required")
        self.base = self.pe.OPTIONAL_HEADER.ImageBase

    def offset(self, rva, size):
        # Restrict reads to raw-backed sections. PE zero-fill is not evidence
        # of a file-backed schema record. Reject ambiguous section mappings.
        matches = []
        for section in self.pe.sections:
            delta = rva - section.VirtualAddress
            if 0 <= delta and size <= section.SizeOfRawData and delta <= section.SizeOfRawData - size:
                off = section.PointerToRawData + delta
                if 0 <= off <= len(self.data) - size:
                    matches.append(off)
        if len(matches) != 1:
            raise ValueError("Unbacked or ambiguous RVA")
        return matches[0]

    def read(self, rva, fmt):
        return struct.unpack_from(fmt, self.data, self.offset(rva, struct.calcsize(fmt)))[0]

    def string(self, va):
        rva = va - self.base
        off = self.offset(rva, 1)
        end = self.data.find(b"\0", off, min(off + 256, len(self.data)))
        if end < 0:
            raise ValueError("Unterminated name")
        self.offset(rva, end - off + 1)
        name = self.data[off:end].decode("ascii")
        if not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9:]*", name):
            raise ValueError("Invalid name")
        return name

    def noncode_rva(self, offset, size):
        matches = []
        for section in self.pe.sections:
            delta = offset - section.PointerToRawData
            if (not section.Characteristics & 0x20000000 and 0 <= delta and
                    size <= section.SizeOfRawData and delta <= section.SizeOfRawData - size):
                matches.append(section.VirtualAddress + delta)
        if len(matches) != 1:
            raise ValueError("Record is not in one data section")
        return matches[0]

    def records(self, name):
        found = {}
        for string_match in re.finditer(re.escape(name.encode() + b"\0"), self.data):
            try:
                name_rva = self.noncode_rva(string_match.start(), len(name) + 1)
            except ValueError:
                continue
            pointer = struct.pack("<Q", self.base + name_rva)
            for ref in re.finditer(re.escape(pointer), self.data):
                if ref.start() % 8 or ref.start() < 8:
                    continue
                for size_at, count_at, fields_at in RECORD_LAYOUTS:
                    try:
                        rva = self.noncode_rva(ref.start() - 8, fields_at + 8)
                        size = self.read(rva + size_at, "<I")
                        count = self.read(rva + count_at, "<H")
                        fields = self.read(rva + fields_at, "<Q") - self.base
                        if not 0 < size <= 0x100000 or not 0 < count <= 2048:
                            continue
                        self.offset(fields, count * 0x20)
                        entries = {}
                        for n in range(count):
                            field_rva = fields + n * 0x20
                            field_name = self.string(self.read(field_rva, "<Q"))
                            value = self.read(field_rva + 0x10, "<i")
                            if not 0 <= value < size or field_name in entries:
                                raise ValueError("Invalid or duplicate field")
                            entries[field_name] = {"offset": value, "record_rva": hex(field_rva)}
                        found[(rva, size_at)] = {
                            "record_rva": hex(rva), "name_rva": hex(name_rva), "size": size,
                            "record_layout": {"size_at": size_at, "count_at": count_at, "fields_at": fields_at},
                            "fields": entries,
                        }
                    except (ValueError, UnicodeError, struct.error):
                        continue
        return list(found.values())


def inspect(data, names=CLASSES):
    image = Image(data)
    classes = {}
    for name in names:
        candidates = image.records(name)
        classes[name] = {"status": "unique_static_record" if len(candidates) == 1 else
                         "missing" if not candidates else "ambiguous", "candidates": candidates}
    return {
        "format": "cs2overlay.skin-schema-inspection.v1",
        "observed_utc": datetime.now(timezone.utc).isoformat(),
        "sha256": hashlib.sha256(data).hexdigest().upper(), "file_size": len(data),
        "machine": image.pe.FILE_HEADER.Machine,
        "timestamp": image.pe.FILE_HEADER.TimeDateStamp,
        "image_size": image.pe.OPTIONAL_HEADER.SizeOfImage, "classes": classes,
        "limits": ["Static field metadata only; no engine function ABI or thread contract",
                   "Does not establish vector ownership, resource readiness, or runtime acceptance"],
    }


def compare(report, data):
    parsed = json.loads(data)
    reference = parsed["client.dll"]["classes"]
    if not isinstance(reference, dict):
        raise ValueError("Invalid comparison classes")
    differences = []
    checked = 0
    for name, result in report["classes"].items():
        if result["status"] != "unique_static_record":
            continue
        fields = reference.get(name, {}).get("fields", {})
        if not isinstance(fields, dict):
            raise ValueError("Invalid comparison fields")
        for field, info in result["candidates"][0]["fields"].items():
            expected = fields.get(field)
            checked += 1
            if type(expected) is not int or expected != info["offset"]:
                differences.append({"class": name, "field": field,
                                    "file_offset": info["offset"], "reference_offset": expected})
    return {"sha256": hashlib.sha256(data).hexdigest().upper(), "checked_fields": checked,
            "differences": differences, "limit": "Agreement does not prove matching module identity"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--compare", type=Path, help="Optional cs2-dumper client_dll.json; never installed")
    parser.add_argument("--expected-sha256", help="Refuse an unexpected input before extracting")
    args = parser.parse_args()
    try:
        source = args.client.resolve(strict=True)
        output = args.output.resolve()
        # Keep all generated data outside the installation's game directory.
        game_dir = source.parent
        while game_dir.parent != game_dir and game_dir.name.lower() != "game":
            game_dir = game_dir.parent
        protected = game_dir.parent if game_dir.name.lower() == "game" else source.parent
        if output == source or output.is_relative_to(protected):
            raise ValueError("Output must be outside the game/input directory")
        if args.compare and output == args.compare.resolve():
            raise ValueError("Output cannot overwrite the comparison input")
        if not 0 < source.stat().st_size <= 256 * 1024 * 1024:
            raise ValueError("Input size must be in (0, 256 MiB]")
        data = source.read_bytes()
        digest = hashlib.sha256(data).hexdigest().upper()
        if args.expected_sha256 and digest != args.expected_sha256.upper():
            raise ValueError("Input SHA-256 does not match --expected-sha256")
        report = inspect(data)
        report["path"] = str(source)
        if args.compare:
            if args.compare.stat().st_size > 32 * 1024 * 1024:
                raise ValueError("Comparison input exceeds 32 MiB")
            report["comparison"] = compare(report, args.compare.read_bytes())
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(f"SHA-256 {digest}")
        for name, result in report["classes"].items():
            print(f"{name}: {result['status']}")
        print(f"Report: {output}")
        return 0 if all(x["status"] == "unique_static_record" for x in report["classes"].values()) else 1
    except (OSError, ValueError, KeyError, TypeError, pefile.PEFormatError) as error:
        print(f"Inspection failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
