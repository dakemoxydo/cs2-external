# Current handoff

Recorded 2026-12-12, Europe/Moscow. Start with [DEVELOPMENT.md](DEVELOPMENT.md)
for source methods and [README.md](README.md) for documentation navigation.

## Latest weapon fix: Legacy finish geometry

2026-12-12: the user reported smeared Legacy weapon finishes. The importer had
retained `legacy_model` only in display names, and the paint callback never
selected the matching firearm geometry. Catalog v2 now preserves typed flags;
the guarded native callback sets the world and first-person HUD `body` choices.
Readback checks mesh selection as well as paint values. This covers the 899
Legacy and 557 current-model firearm entries, rather than only AK-47.

Release build, static native checks, seven relevant CTest checks, additional
catalog/geometry regressions and both UI interaction fixtures passed. The new
EXE and catalog are installed with matching hashes and diagnostics-only OFF.
See [the method, limits, commands and paired rollback](weapon-legacy-geometry-2026-12-12.md).
Visible UV acceptance is not run; next operation is the user's new Asiimov test.
The prior EXE and version-1 catalog are preserved together under
`build/weapon-geometry-fix/before/`; an old executable requires its matching
catalog. Existing glove and preview implementations remain connected.

## Latest menu fix: restored ESP / Chams preview

2026-12-12: restored the preview pane at the user's saved 1180 x 728 menu size.
The old wide-layout threshold hid it; the new fit rule allows one settings
column beside the existing 320-pixel preview. The regression failed before
the change and the complete offline menu check passed afterward with captures
disabled. Release build and installation passed; cosmetics remain active.
See [menu-layout.md](menu-layout.md#restored-esp-and-chams-preview-visibility)
for commands, source behavior, hashes and limits. The confirmed glove binary
was preserved in `build/preview-restore/cs2overlay-gloves-confirmed-before.exe`.
That milestone's hash and mode are in `build/preview-restore/artifacts.json`.

## Latest glove implementation: native default-bodygroup repair

2026-12-12: the user requested completing glove application. The installed
Release package now has diagnostics-only **OFF** and calls the exact client's
native default-glove bodygroup switch before visual regeneration. Glove Apply
uses its own refresh mask and preserves knife state. Model/team changes reset
glove state; resource loading and a disappearing actor have a three-attempt
budget. Build, six CTest checks, browser interactions without captures, static
native reconstruction and installed-mode/hash verification passed.

See [the exact method, artifacts, commands and rollback](glove-bodygroup-repair-2026-12-12.md).
The user confirmed on 2026-12-12 that the delivered glove change worked. The
reported appearance failure is complete. A frozen 127-record prefix of the
user-operated session preserves three successful glove callbacks/readbacks,
two glove finishes and automatic reapplication after one alternate T-agent.
Raw evidence and its summary are in `docs/evidence/glove-success-2026-12-12.*`;
the method guide records the hash, sequence anchors and exact scope.

No further fix is pending for that reported symptom. Preserve the native
default-bodygroup step, scoped Apply, current-attribute readback and model-change
invalidation when maintaining the feature. Revalidate bindings after a client
update. CT/all-agent coverage, respawn, resource-pending recovery and animation
timings remain not run in-game. No new target execution accompanied this
documentation update; the evidence is the user's run plus their visual report.

## Earlier glove issue and read-only baseline

2026-12-12: requested glove repair is **partial**. The user confirmed unchanged
gloves after the `08:40` session, despite successful item readback and returns
from native updater RVA `0xC608A0`. Its private pawn state/`low-res gloves` path
must be distinguished from `C_CS2HudModelArms` at pawn handle field `0x1DD8`.
See [the current evidence and capture contract](skin-methods.md#first-person-failure-after-the-visual-updater-repair).

A read-only diagnostic tool is complete at `scripts/capture_glove_visuals.py`.
`python scripts/capture_glove_visuals.py --self-test` passed on the Python
process with synthetic actor/model fixtures; `--help` passed. The earlier
standalone capture attempt exited 2 with zero matching instances. Subsequently,
the user's 09:21 overlay session supplied a complete read-only baseline:
30 successful snapshots with matching native/SDK actor results and captured
`C_CS2HudModelArms` model `agents/models/tm_phoenix/tm_phoenix.vmdl`.
The separate world-glove actor was missing. See the
[session analysis and exact artifact identity](glove-session-2026-12-12.md).
The read-only runtime acquisition check has passed for this session; it is no
longer awaiting an initial live sample. During subsequent offline analysis,
`cs2.exe` was absent. No further native mutation or visual acceptance is claimed.

Inspect the separate first-person/world observations before drawing conclusions
about appearance. The agent model name alone does not establish a visual defect.
The 08:32 visual-updater build did not fix the user's first-person symptom.

## Historical read-only diagnostic package

For the earlier baseline, the user requested logging/debug instrumentation and an iterative
log-driven investigation. They explicitly prohibit screenshots/video and will
report visible acceptance themselves. They also report progressively slower
weapon animations after repeated glove Apply. The then-shared Retry reset knife
state as well as glove state; its causal role remains a hypothesis. The latest
category-specific Apply removes that shared reset.

The baseline package was configured with
`CS2OVERLAY_COSMETIC_DIAGNOSTICS_ONLY=ON`: all four cosmetic dispatch paths and
cosmetic writes are blocked, and the diagnostic handle requests read/query/
synchronize rights. Apply starts a 30-second read-only sampling window.
`cs2overlay.exe --diagnostic-info` confirms the mode without opening CS2.

Connected instrumentation is in `src/features/skins/glove_diagnostics.*` and
the cosmetic controller. The next overlay launch creates
`build/Release/cs2overlay-gloves-debug.jsonl` and a unique retained JSONL archive
in `build/Release/logs/`. Snapshots separate first-person/world actors and
native/SDK tables; failed reads report exact stages/addresses/Win32 errors.
File framing, flushes, concurrency and archive preservation have synthetic
tests. Release x64 build, five relevant CTest checks and installed-mode inspection
passed; evidence is in `build/glove-debug-setup/`. Live read-only collection
passed in the 09:21 session; archive sequence 6..35 contains its 30 snapshots.

The baseline did not apply the glove selection. The embedded item remained
definition 0 with no attributes, while selection was definition 5031 / paint
1439. That is expected with cosmetic dispatch disabled. No animation timings
or user report of baseline animation speed are present, so the slowdown cause
remains unmeasured. The earlier proposed performance comparison requires the
user's account of animation speed and matched timing measurements if pursued.
It is separate from the subsequently confirmed glove appearance repair.
See [the exact workflow and commands](glove-debugging.md). Do not use graphics
captures or claim that a callback/model read proves visual acceptance.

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
