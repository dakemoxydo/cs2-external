"""Synthetic PE tests for the offline inspector; no installed-game dependency."""
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

spec = importlib.util.spec_from_file_location(
    "inspect_skin_schema", Path(__file__).resolve().parents[1] / "scripts/inspect_skin_schema.py")
inspector = importlib.util.module_from_spec(spec)
spec.loader.exec_module(inspector)
NAME = "CEconItemAttribute"
BASE = 0x180000000


def fixture():
    data = bytearray(0x1400)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", data, 0x84, 0x8664, 1, 123, 0, 0, 0xF0, 0x2022)
    struct.pack_into("<H", data, 0x98, 0x20B)
    struct.pack_into("<Q", data, 0x98 + 24, BASE)
    struct.pack_into("<II", data, 0x98 + 32, 0x1000, 0x200)
    struct.pack_into("<II", data, 0x98 + 56, 0x3000, 0x400)
    section = 0x98 + 0xF0
    data[section:section + 8] = b".rdata\0\0"
    struct.pack_into("<IIII", data, section + 8, 0x1000, 0x1000, 0x1000, 0x400)
    struct.pack_into("<I", data, section + 36, 0x40000040)
    # File offset 0x600 is RVA 0x1200. Current class record profile.
    struct.pack_into("<Q", data, 0x608, BASE + 0x1400)
    struct.pack_into("<IH", data, 0x620, 0x48, 1)
    struct.pack_into("<Q", data, 0x630, BASE + 0x1300)
    struct.pack_into("<Q", data, 0x700, BASE + 0x1500)
    struct.pack_into("<i", data, 0x710, 0x30)
    data[0x800:0x800 + len(NAME) + 1] = NAME.encode() + b"\0"
    data[0x900:0x908] = b"m_Value\0"
    return data


def result(data):
    return inspector.inspect(bytes(data), [NAME])["classes"][NAME]


class InspectorTests(unittest.TestCase):
    def test_hash_guard_creates_no_report(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "input" / "client.dll"
            source.parent.mkdir()
            source.write_bytes(fixture())
            output = root / "report.json"
            run = subprocess.run([sys.executable, spec.origin, "--client", str(source),
                                  "--output", str(output), "--expected-sha256", "0" * 64],
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 2)
            self.assertIn("SHA-256", run.stderr)
            self.assertFalse(output.exists())
            self.assertEqual(source.read_bytes(), fixture())

    def test_output_guard_protects_game_directory(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "installation/game/csgo/bin/win64/client.dll"
            source.parent.mkdir(parents=True)
            source.write_bytes(fixture())
            for output in [source, root / "installation/report.json"]:
                run = subprocess.run([sys.executable, spec.origin, "--client", str(source),
                                      "--output", str(output)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 2)
                self.assertIn("outside", run.stderr)
            self.assertEqual(source.read_bytes(), fixture())

    def test_extract_and_anchors(self):
        value = result(fixture())
        self.assertEqual(value["status"], "unique_static_record")
        candidate = value["candidates"][0]
        self.assertEqual(candidate["record_rva"], "0x1200")
        self.assertEqual(candidate["size"], 0x48)
        self.assertEqual(candidate["fields"]["m_Value"], {"offset": 0x30, "record_rva": "0x1300"})

    def test_zero_field_offset_is_valid(self):
        data = fixture(); struct.pack_into("<i", data, 0x710, 0)
        self.assertEqual(result(data)["candidates"][0]["fields"]["m_Value"]["offset"], 0)

    def test_ambiguity_is_retained(self):
        data = fixture(); data[0xA00:0xA38] = data[0x600:0x638]
        self.assertEqual(result(data)["status"], "ambiguous")

    def test_invalid_field_range(self):
        for value in [-1, 0x48, 0x100000]:
            data = fixture(); struct.pack_into("<i", data, 0x710, value)
            self.assertEqual(result(data)["status"], "missing")

    def test_truncated_or_unbacked_table(self):
        data = fixture(); struct.pack_into("<Q", data, 0x630, BASE + 0x1FF0)
        self.assertEqual(result(data)["status"], "missing")

    def test_invalid_name_or_count(self):
        data = fixture(); data[0x900] = 0xFF
        self.assertEqual(result(data)["status"], "missing")
        data = fixture(); struct.pack_into("<H", data, 0x624, 2049)
        self.assertEqual(result(data)["status"], "missing")

    def test_non_x64_rejected(self):
        data = fixture(); struct.pack_into("<H", data, 0x84, 0x14C)
        with self.assertRaises(ValueError):
            inspector.inspect(bytes(data), [NAME])

    def test_comparison_does_not_accept_boolean_as_offset(self):
        data = fixture(); struct.pack_into("<i", data, 0x710, 0)
        report = inspector.inspect(bytes(data), [NAME])
        reference = {"client.dll": {"classes": {NAME: {"fields": {"m_Value": False}}}}}
        comparison = inspector.compare(report, json.dumps(reference).encode())
        self.assertEqual(comparison["checked_fields"], 1)
        self.assertEqual(len(comparison["differences"]), 1)
        reference["client.dll"]["classes"][NAME]["fields"]["m_Value"] = 0
        self.assertEqual(inspector.compare(report, json.dumps(reference).encode())["differences"], [])


if __name__ == "__main__":
    unittest.main()
