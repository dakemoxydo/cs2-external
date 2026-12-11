"""Export standalone weapon-preview GLBs from a local CS2 installation."""

import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


WEAPONS = {
    "ak47": "ak47/weapon_rif_ak47",
    "m4a1s": "m4a1_silencer/weapon_rif_m4a1_silencer",
    "glock": "glock18/weapon_pist_glock18",
}


def pack_preview(source: Path, destination: Path) -> None:
    raw = source.read_bytes()
    if len(raw) < 28:
        raise ValueError(f"Truncated GLB header: {source}")
    magic, version, total, json_size, json_type = struct.unpack_from("<4sIII4s", raw)
    if (magic, version, total, json_type) != (b"glTF", 2, len(raw), b"JSON"):
        raise ValueError(f"Invalid GLB: {source}")
    binary_header = 20 + json_size
    binary_start = binary_header + 8
    if json_size % 4 or binary_start > len(raw):
        raise ValueError(f"Invalid JSON chunk size: {source}")
    bin_size, bin_type = struct.unpack_from("<I4s", raw, binary_header)
    if bin_type != b"BIN\x00" or bin_size % 4 or binary_start + bin_size != len(raw):
        raise ValueError(f"Invalid binary chunk: {source}")
    doc = json.loads(raw[20:binary_header])
    binary = bytearray(raw[binary_start:])

    (mesh,) = [mesh for mesh in doc["meshes"] if mesh["name"].endswith(".body_hd")]
    mesh["primitives"] = [
        primitive for primitive in mesh["primitives"]
        if doc["materials"][primitive["material"]]["name"] != "sticker_gaps"
    ]
    if not mesh["primitives"]:
        raise ValueError(f"Preview mesh has no renderable primitives: {source}")
    images, textures, materials = [], [], []
    for primitive in mesh["primitives"]:
        material = doc["materials"][primitive["material"]]
        pbr = material["pbrMetallicRoughness"]
        base_color = pbr["baseColorTexture"].copy()
        texture = doc["textures"][base_color["index"]]
        image = doc["images"][texture["source"]]
        image_bytes = (source.parent / Path(image["uri"]).name).read_bytes()
        view = len(doc["bufferViews"])
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(binary),
                                   "byteLength": len(image_bytes)})
        binary.extend(image_bytes)
        binary.extend(b"\x00" * (-len(binary) % 4))
        textures.append({"source": len(images)})
        images.append({"bufferView": view, "mimeType": "image/png"})
        base_color["index"] = len(textures) - 1
        preview_pbr = {"baseColorTexture": base_color}
        if "baseColorFactor" in pbr:
            preview_pbr["baseColorFactor"] = pbr["baseColorFactor"]
        preview_material = {"name": material["name"], "pbrMetallicRoughness": preview_pbr}
        for key in ("alphaMode", "alphaCutoff", "doubleSided"):
            if key in material:
                preview_material[key] = material[key]
        primitive["material"] = len(materials)
        primitive["attributes"] = {key: value for key, value in primitive["attributes"].items()
                                   if not key.startswith(("JOINTS_", "WEIGHTS_"))}
        materials.append(preview_material)

    doc.update(buffers=[{"byteLength": len(binary)}], images=images,
               textures=textures, materials=materials, meshes=[mesh],
               nodes=[{"mesh": 0}], scenes=[{"nodes": [0]}], scene=0)
    doc.pop("skins", None)
    doc.pop("animations", None)
    payload = json.dumps(doc, separators=(",", ":")).encode()
    payload += b" " * (-len(payload) % 4)
    with destination.open("wb") as output:
        output.write(struct.pack("<4sIII4s", b"glTF", 2, 28 + len(payload) + len(binary),
                                 len(payload), b"JSON"))
        output.write(payload)
        output.write(struct.pack("<I4s", len(binary), b"BIN\x00"))
        output.write(binary)


def main() -> None:
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("source2viewer", type=Path)
    args.add_argument("pak", type=Path, help="CS2 game/csgo/pak01_dir.vpk")
    args.add_argument("--out", type=Path,
                      default=Path(__file__).resolve().parents[1] / "assets" / "skin_preview")
    options = args.parse_args()
    options.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as temporary, tempfile.TemporaryDirectory(dir=options.out) as staging:
        directory = Path(temporary)
        for name, resource in WEAPONS.items():
            raw = directory / f"{name}.glb"
            subprocess.run([str(options.source2viewer.resolve()), "-i", str(options.pak.resolve()),
                            "-f", f"weapons/models/{resource}.vmdl_c", "-o", str(raw),
                            "--gltf_export_format", "glb", "--gltf_export_materials", "-q"],
                           check=True)
            pack_preview(raw, Path(staging) / f"{name}.glb")
        for name in WEAPONS:
            destination = options.out / f"{name}.glb"
            (Path(staging) / destination.name).replace(destination)
            print(f"{destination}: {destination.stat().st_size:,} bytes", flush=True)


if __name__ == "__main__":
    main()
