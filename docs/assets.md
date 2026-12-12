# Assets and maintenance

## Required resources

| Resource | Consumer | Repository status |
| --- | --- | --- |
| `assets/cosmetics/` | Offline Skins cards and catalog | Tracked; keep license/notice |
| `assets/player_preview/` | Chams and player menu previews | Local GLB/catalog pack |
| `assets/maps/` | Occlusion, grenade prediction and bullet surfaces | Local physics GLB pack |
| `assets/skin_preview/` | Retained `--self-test-skins` artistic preview | Optional local GLBs |
| `assets/launcher/`, `assets/fonts/` | Launcher and interface | Background and Ubuntu tracked; original CyGrotesk OTF local |

Keep the normal installed application at `build/Release/` for compatibility.
The interface uses CyGrotesk Grand Dark for headings/navigation and Ubuntu
Regular for body text; see [typography rules](menu-layout.md#typography-rules).
Ship `Ubuntu-Regular.ttf`, `UFL.txt`, `COPYRIGHT.txt` and the existing
`CyGroteskGrand-Dark.otf` together in the installed `fonts/` directory.
Profiles and offset caches beside that executable are persistent state. Use
`cmake --install build --config Release --prefix build/Release` to refresh it.
An optional separate distribution can use `--prefix dist`; moving/deleting the
current installation is not part of cleanup. Do not remove source maps or
agent GLBs merely because the installed copy is identical: installation needs
the source pack again and a clean clone does not contain those local files.

## Physics-map packing

The Source2Viewer exports contain render normals/UVs unused by the production
physics loader. `scripts/pack_map_geometry.py` repacks triangle POSITION and
index accessors into tightly packed buffers. It preserves their raw element
bytes, component types, mesh order/names, scene/node metadata and clip groups.
It does not simplify triangles, weld vertices, quantize coordinates or change
Source units/axes. Visibility and grenade filtering still use the same names.

The CLI accepts only one internal GLB buffer with bounded accessors. External
buffers, sparse/normalized accessors, unsupported extensions/animation/skins,
invalid indices and malformed chunks fail explicitly. Output is written to a
separate directory, read back and fingerprinted before atomic publication.
Keep originals until the independent C++ comparison passes.

```powershell
python scripts/pack_map_geometry.py --input-dir assets/maps --output-dir build/packed-maps --report build/map-packing.json
cmake --build build --config Release --target cs2overlay_map_geometry_compare --parallel 1 -- /nodeReuse:false
& .\build\tests\Release\cs2overlay_map_geometry_compare.exe .\assets\maps .\build\packed-maps
```

The comparator calls the actual `LoadPhysicsGlb` for every map and both
`Visibility` and `Grenades` purposes. Vertex bytes, indices and bounds must
match exactly. After success, publish the verified files to `assets/maps`,
update `assets/map_geometry_manifest.json`, then install. Do not remove the
originals before their identities and successful comparison have been recorded.

The manifest records the 26 packed files, original/packed hashes, sizes and
geometry fingerprints. These local game-derived GLBs are deliberately not
uploaded to GitHub. A future exporter run can use the same packing/check path.
The compact pack remains a standard GLB v2 consumed by the existing loader.

## Tests and cleanup

The HUD regression creates a PID-specific synthetic map beside its executable
and removes it after use. It never writes a real Mirage file. Parser/physics
fixtures share `tests/physics_glb_fixture.h`. `cs2overlay.map_packer` exercises
strided data, clip groups, saved output, malformed inputs and independent native
loader comparison. Python 3.10+ and its standard library are sufficient.
The default suite needs no installed game, exporter or local map/agent packs.

Ordinary temporary exports and separate preview builds can be removed after
their results have been retained. Cleanup on 2026-12-12 removed the seven
audited temporary paths (3,767,192,214 bytes). It retained canonical tools,
all current resources, source/test files, installed binaries, runtime state and
the old Git recovery bundle. Map comparison and packing reports are in `build/`;
current validation totals are in [HANDOFF.md](HANDOFF.md).
