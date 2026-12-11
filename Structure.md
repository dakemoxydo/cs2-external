# Project structure

This file is the directory/ownership map. Keep execution contracts and change
rules in [DEVELOPMENT.md](docs/DEVELOPMENT.md), user commands in
[README.md](README.md) and current validation in [HANDOFF.md](docs/HANDOFF.md).

| Path | Ownership |
| --- | --- |
| `src/main.cpp` | Direct/launcher entry points and explicit offline self-tests |
| `src/launcher/` | Launcher UI, launched-process session and stop/status channels |
| `src/core/application/` | Initialization, memory/render loops and teardown |
| `src/core/game/` | Immutable snapshots, player/grenade acquisition and validity |
| `src/core/sdk/` | Entity/schema interfaces, offset parsing, cache and updates |
| `src/core/process/`, `src/core/memory/` | Bound process/module access and pattern scanning |
| `src/core/math/`, `src/core/world/` | Projection, physics GLB parsing, collision and BVH |
| `src/features/` | Feature lifecycle and individual gameplay/cosmetic implementations |
| `src/render/` | Window/DX11, drawing, menus, model and image previews |
| `src/config/`, `src/input/`, `src/ui/` | Profiles, input/key state and appearance |
| `tests/` | Asset-independent synthetic regressions and explicit optional asset checks |
| `scripts/` | Resource import/packing and read-only installed-client inspectors |
| `assets/cosmetics/` | Tracked offline catalog, images, license and notice |
| `assets/player_preview/` | Local skinned agent GLBs/catalog used by Chams and player previews |
| `assets/maps/` | Local packed physics GLBs used by Chams, Grenades and BulletFx |
| `assets/skin_preview/` | Retained optional three-weapon artistic preview assets |
| `assets/map_geometry_manifest.json` | Packed map identities and geometry fingerprints |
| `external/imgui/` | Pinned Dear ImGui Git submodule |
| `.github/workflows/` | Windows CI build and offline suite |

## Runtime model

The memory thread acquires telemetry and publishes immutable `GameSnapshot`s.
The render thread consumes snapshots, committed settings and input, dispatches
enabled features and draws through DX11. Map loading and offset jobs have
bounded asynchronous ownership. Missing reads invalidate data; they are not
successful zero-valued observations.

`FeatureManager` owns feature lifecycle and exception quarantine. Registration
is idempotent and activation is lazy. Disabling features clears transient state;
GPU consumers are destroyed before their renderer dependencies. The general
telemetry path is read-only. Optional cosmetics have a separate mutation path.

## Skins

`src/features/skins/` owns one process-bound cosmetic controller and one pending
SDL main-thread operation. Knife, finish, agent and glove switches are
independent and default-off. Native bindings, callback guards, resource lifetime
and readback are described once in [skin-methods.md](docs/skin-methods.md).
Exact-client provenance is in
[skins-main-thread-2000952.md](docs/skins-main-thread-2000952.md).

## Assets and outputs

- `build/bin/Release/`: compiled overlay and launcher.
- `build/tests/Release/`: offline tests and generated test resources.
- `build/Release/`: normal installed application; preserve its user profiles,
  offset cache and needed assets when refreshing binaries.
- `configs/` and `cache_offsets/` beside the executable: persistent user/runtime
  state; neither is source-authored fixed game layout data.
- `tools/Source2Viewer/`: canonical local exporter; not required to run tests.

Maps and agent GLBs remain local resource packs, excluded from Git. The
[asset guide](docs/assets.md) documents packing, validation and installation.
Tests create their own small map and do not require these game-derived packs.
Do not delete `model_preview.cpp` or `player_preview/`: player previews and
Chams use them. The older `--self-test-skins` path is retained deliberately.

## Changes

Add new sources explicitly to `CMakeLists.txt`. Register persistent settings in
`ConfigManager::BuildRegistry`, normalize input and verify save/load. Keep
acquisition, simulation, drawing and optional native mutations separate.
Revalidate asynchronous identity before acting and retain resources until their
consumers finish. Run affected tests, then the full suite for shared changes.
Update the owning feature guide rather than duplicating methods here.
