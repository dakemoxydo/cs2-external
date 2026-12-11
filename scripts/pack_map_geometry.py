"""Pack Source2Viewer physics GLBs without changing collision geometry.

Retains mesh names/order, triangle primitives, raw POSITION/index elements and
scene metadata. Removes unused render attributes/materials/images. Writes to a
separate directory, verifies a geometry fingerprint, then publishes atomically.
Only Python's standard library is required. No game process or files are used.
"""
import argparse
import array
import copy
import hashlib
import json
import mmap
import os
from pathlib import Path
import struct
import sys
import tempfile

MAX_BYTES = 512 * 1024 * 1024
WIDTHS = {5121: 1, 5123: 2, 5125: 4, 5126: 4}


def number(obj, key, default=None):
    value = obj.get(key, default)
    if type(value) is not int or value < 0:
        raise ValueError(f"Invalid nonnegative integer: {key}")
    return value


class Glb:
    def __init__(self, data):
        self.data = data
        if not 28 <= len(data) <= MAX_BYTES:
            raise ValueError("Invalid GLB size")
        magic, version, total, length, kind = struct.unpack_from("<4sIIII", data)
        if magic != b"glTF" or version != 2 or total != len(data) or kind != 0x4E4F534A or length % 4:
            raise ValueError("Invalid GLB v2 header")
        end = 20 + length
        if end > len(data) - 8:
            raise ValueError("Truncated JSON chunk")
        self.doc = json.loads(data[20:end])
        size, kind = struct.unpack_from("<II", data, end)
        self.start = end + 8
        if kind != 0x004E4942 or size % 4 or size != len(data) - self.start:
            raise ValueError("Invalid BIN chunk")
        self.size = size
        doc = self.doc
        if doc.get("asset", {}).get("version") != "2.0" or len(doc.get("buffers", [])) != 1:
            raise ValueError("Expected one GLB buffer")
        buffer = doc["buffers"][0]
        if "uri" in buffer or number(buffer, "byteLength") > size:
            raise ValueError("External or truncated buffer")
        if any(doc.get(key) for key in ("extensionsRequired", "extensionsUsed", "extensions", "skins", "animations")):
            raise ValueError("Unsupported physics extensions, skins or animations")

    def accessor(self, index, position):
        if type(index) is not int or index < 0:
            raise ValueError("Invalid accessor index")
        a = self.doc["accessors"][index]
        if "sparse" in a or a.get("normalized", False) or a.get("extensions"):
            raise ValueError("Unsupported accessor")
        component = number(a, "componentType")
        if position:
            if a.get("type") != "VEC3" or component != 5126:
                raise ValueError("Expected float VEC3 positions")
            element = 12
        else:
            if a.get("type") != "SCALAR" or component not in (5121, 5123, 5125):
                raise ValueError("Expected unsigned scalar indices")
            element = WIDTHS[component]
        v = self.doc["bufferViews"][number(a, "bufferView")]
        if number(v, "buffer") != 0 or v.get("extensions"):
            raise ValueError("Unsupported buffer view")
        start, length = number(v, "byteOffset", 0), number(v, "byteLength")
        offset, count = number(a, "byteOffset", 0), number(a, "count")
        stride = number(v, "byteStride", element)
        if (not count or count > 48 * 1024 * 1024 or stride < element or
                start > self.size or length > self.size - start or offset > length or
                element > length - offset or count - 1 > (length - offset - element) // stride):
            raise ValueError("Accessor exceeds buffer bounds")
        start += self.start + offset
        if stride == element:
            payload = self.data[start:start + count * element]
        else:
            payload = bytearray(count * element)
            for n in range(count):
                payload[n * element:(n + 1) * element] = self.data[start + n * stride:start + n * stride + element]
        return a, payload


def fingerprint(glb):
    digest = hashlib.sha256()
    # Mesh names and order affect clip filtering; scenes/transforms stay intact.
    metadata = {k: glb.doc[k] for k in ("nodes", "scenes", "scene") if k in glb.doc}
    digest.update(json.dumps(metadata, sort_keys=True, separators=(",", ":")).encode())
    for mesh in glb.doc["meshes"]:
        digest.update(json.dumps({k: v for k, v in mesh.items() if k != "primitives"}, sort_keys=True).encode())
        for primitive in mesh["primitives"]:
            if number(primitive, "mode", 4) != 4 or primitive.get("targets") or primitive.get("extensions"):
                raise ValueError("Expected plain triangle physics primitives")
            position, vertices = glb.accessor(primitive["attributes"]["POSITION"], True)
            digest.update(struct.pack("<Q", position["count"]))
            digest.update(vertices)
            if "indices" in primitive:
                index, indices = glb.accessor(primitive["indices"], False)
                values = array.array({5121: "B", 5123: "H", 5125: "I"}[index["componentType"]], indices)
                if sys.byteorder != "little":
                    values.byteswap()
                if len(values) % 3 or max(values) >= position["count"]:
                    raise ValueError("Invalid triangle index")
                digest.update(struct.pack("<IQ", index["componentType"], len(values)))
                digest.update(indices)
            else:
                if position["count"] % 3:
                    raise ValueError("Incomplete unindexed triangle")
                digest.update(b"unindexed")
    return digest.hexdigest()


def pack(data):
    source = Glb(data)
    before = fingerprint(source)
    doc = copy.deepcopy(source.doc)
    accessors, views, binary, remap = [], [], bytearray(), {}

    def retain(index, position):
        key = (index, position)
        if key not in remap:
            original, payload = source.accessor(index, position)
            binary.extend(b"\0" * (-len(binary) % 4))
            views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(payload),
                          "target": 34962 if position else 34963})
            binary.extend(payload)
            a = copy.deepcopy(original)
            a.update(bufferView=len(views) - 1, byteOffset=0)
            accessors.append(a)
            remap[key] = len(accessors) - 1
        return remap[key]

    for mesh in doc["meshes"]:
        for primitive in mesh["primitives"]:
            primitive["attributes"] = {"POSITION": retain(primitive["attributes"]["POSITION"], True)}
            if "indices" in primitive:
                primitive["indices"] = retain(primitive["indices"], False)
            primitive.pop("material", None)
    for key in ("materials", "textures", "images", "samplers", "skins", "animations"):
        doc.pop(key, None)
    doc.update(accessors=accessors, bufferViews=views, buffers=[{"byteLength": len(binary)}])
    binary.extend(b"\0" * (-len(binary) % 4))
    payload = json.dumps(doc, ensure_ascii=False, separators=(",", ":")).encode()
    payload += b" " * (-len(payload) % 4)
    result = struct.pack("<4sIII4s", b"glTF", 2, 28 + len(payload) + len(binary), len(payload), b"JSON")
    result += payload + struct.pack("<I4s", len(binary), b"BIN\0") + binary
    if fingerprint(Glb(result)) != before:
        raise ValueError("Packed geometry fingerprint differs")
    return result, before


def pack_file(source, destination):
    with source.open("rb") as file:
        with mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ) as data:
            original_sha = hashlib.sha256(data).hexdigest()
            original_size = len(data)
            packed, geometry_sha = pack(data)
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=destination.parent, suffix=".tmp", delete=False) as file:
            temporary = Path(file.name)
            file.write(packed)
        # Verify saved content before replacing any existing output.
        saved = temporary.read_bytes()
        if saved != packed or fingerprint(Glb(saved)) != geometry_sha:
            raise ValueError("Saved packed artifact failed validation")
        os.replace(temporary, destination)
    finally:
        if temporary and temporary.exists():
            temporary.unlink()
    return {"file": source.name, "original_bytes": original_size, "packed_bytes": len(packed),
            "original_sha256": original_sha, "packed_sha256": hashlib.sha256(packed).hexdigest(),
            "geometry_sha256": geometry_sha, "geometry_check": "passed"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-dir", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    source, destination = args.input_dir.resolve(strict=True), args.output_dir.resolve()
    report_path = args.report.resolve()
    if destination == source or destination.is_relative_to(source) or report_path.is_relative_to(source):
        parser.error("Outputs must be outside the input directory")
    files = sorted(source.glob("*.glb"))
    if not files:
        parser.error("No GLB inputs")
    report = {"format": "cs2overlay.physics-packing.v1", "input": str(source), "output": str(destination), "maps": []}
    for file in files:
        record = pack_file(file, destination / file.name)
        report["maps"].append(record)
        print(f"{file.name}: {record['original_bytes']} -> {record['packed_bytes']}; geometry unchanged", flush=True)
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
