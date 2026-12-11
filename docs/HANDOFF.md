# Current handoff

Recorded 2026-12-12, Europe/Moscow. Start with [DEVELOPMENT.md](DEVELOPMENT.md)
for source methods and [README.md](README.md) for documentation navigation.

## Delivered maintenance

- Removed the seven audited temporary paths: 3,767,192,214 bytes. Current
  installation, profiles/cache, canonical exporter, agent/cosmetic resources,
  optional preview/self-test and Git recovery bundle were preserved.
- Consolidated cosmetic workflow/method/glove documentation and unique evidence.
  Removed superseded manuals/forum notes; originals remain in Git at `b1eebfb`.
  Structure is now a directory map; DEVELOPMENT owns engineering methods.
- HUD tests create an isolated synthetic GLB instead of requiring local Mirage.
  Physics fixtures are shared. CI treats an empty test inventory as a failure.
- Added the standard-library Python map packer, malformed-input tests and an
  independent production-loader comparator. All 26 maps passed byte-exact
  comparison for both Visibility and Grenades before publication. Source maps
  were reduced from 2,357.47 MiB to 1,042.98 MiB with no triangle simplification.
  Hashes and geometry fingerprints are in `assets/map_geometry_manifest.json`.

## Verification

All commands ran from `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

| Check | Status | Evidence |
| --- | --- | --- |
| Release x64 build | passed | `build/cleanup-build.log`, exit 0 |
| Full offline suite | passed | 25/25, 15.39 seconds; `build/cleanup-ctest.xml` |
| Asset-free HUD | passed | Copied test executable ran without project assets; its synthetic map was removed |
| Native geometry equivalence | passed | 26 originals/packed maps, both purposes; `build/map-geometry-comparison.log` |
| Real packed-map collision BVH | passed | 26 maps, 22,647,238 triangles; `build/packed-map-bvh.log` |
| Installation and resource hashes | passed | Both EXEs, 26 maps/manifest, 81 agent files, three legacy GLBs and 2,312 cosmetic files matched |
| Cleanup | complete | Seven temporary paths removed; map source/installed copies compacted; approximately 6.08 GiB saved |
| Documentation | passed | Consolidated owning guides, local link/heading review and whitespace check |

Reproduce the build and offline stages:

```powershell
cmake --build build --config Release --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release --output-on-failure --no-tests=error
& .\build\tests\Release\cs2overlay_grenade_tests.exe .\assets\maps
cmake --install build --config Release --prefix build/Release
```

Packing/comparison commands are in [assets.md](assets.md). Exact hashes and
byte totals are retained in `build/cleanup-verification.json`. The saved amount
is the deleted-path total plus the difference between both source/installed map
packs; it is not a measured runtime speedup. Older reports retain their own
milestone counts. All gameplay runtime paths are preserved.

## Preserved behavior and remaining evidence

Grenades remain independent of other toggles and require loaded map geometry.
Held/released estimates retain the configured 3..5-second lifecycle; an inferred
release is an estimate, not an observed projectile. Bullet styles/contact FX,
manual muzzle calibration, inherited eye-origin repair and semantic aim joints
are preserved. Cosmetic methods and native profile remain unchanged.

Live CS2 alignment, new cosmetic visuals, individual HUD/animation cases,
respawn/round behavior and server acceptance remain not run. Automatic animated
muzzle tracking still lacks a verified attachment-transform contract. The
recorded user Butterfly replacement is a separate bounded observation. No game
launch/attach or protection test is part of maintenance verification.
