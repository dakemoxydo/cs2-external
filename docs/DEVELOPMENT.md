# Development and method reference

Updated 2026-12-12 from the current working tree. This guide maps the connected
implementation, including recent eye-origin, tracer and grenade changes. It is
not a claim that every live game path was tested. Read [HANDOFF.md](HANDOFF.md)
for the last recorded outcome and open prerequisites; use the [index](README.md)
to find detailed feature evidence.

## Build, outputs and runtime files

The stack is Windows x64, C++20, MSVC/Visual Studio 2022, CMake 3.24+, Dear ImGui
and Direct3D 11. [CMakeLists.txt](../CMakeLists.txt) explicitly lists translation
units. nlohmann/json 3.11.3 is supplied through FetchContent; ImGui is in
`external/imgui`. Add new `.cpp` files to the application/test targets explicitly.

Run from `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCS2OVERLAY_MUTATE_BINARY=OFF -DBUILD_TESTING=ON -DCS2OVERLAY_BUILD_TESTS=ON
cmake --build build --config Release -j 4
ctest --test-dir build -C Release --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
```

When the dependency is already populated, configuration can add
`-DFETCHCONTENT_FULLY_DISCONNECTED=ON`. [build.bat](../build.bat) with
`--no-pause` provides configure/build/test/install plus required-agent-asset checks.

| Location | Meaning |
| --- | --- |
| `build/bin/Release/cs2overlay.exe` | Compiled overlay; rebuilding does not automatically replace the installed copy |
| `build/bin/Release/GenesisLauncher.exe` | Compiled launcher |
| `build/Release/` | Normal installed launch directory; keep overlay and launcher together |
| `build/tests/Release/` | Offline test executables |
| `configs/<name>.json` beside the executable | User profiles; preserve them when refreshing binaries |
| `cache_offsets/` beside the executable | Offset generations and active generation selection; not source-authored fixed offsets |
| `cs2overlay.log` in process working directory | Runtime diagnostics; logger truncates on initialization, so preserve evidence before restarting |
| `assets/player_preview/` | Skinned agent GLBs and catalog for Chams |
| `assets/maps/` | Source2Viewer world-physics GLBs for occlusion/collision |
| `assets/cosmetics/` | Generated cosmetic catalog, local PNGs and notices |

Launch `build/Release/GenesisLauncher.exe` or the installed overlay directly.
Insert opens the menu; End exits. Launcher sessions set the executable directory
as their working directory. A direct launch can put the log elsewhere.

## Ownership and execution

```mermaid
flowchart LR
  S[Offset snapshot] --> M[Memory update: GameManager]
  M --> G[Immutable GameSnapshot]
  C[Committed settings copy] --> F[FeatureFrame]
  G --> F
  F --> U[Render-thread feature Update]
  U --> R[Feature Render / ImGui / DX11]
  A[Map asset worker] --> U
  C --> K[Optional cosmetic controller]
  K --> Q[Bounded SDL main-thread operation]
```

The application has a memory thread and a render loop. Offset-update jobs and
map loading/BVH construction have additional bounded background ownership.
Ordinary feature `Update` runs on the render thread; its name does not authorize
live process reads there. `Skins` has a separate explicitly enabled transaction
path and operation lifetime; see [skin-methods.md](skin-methods.md).

The CPU collision meshes for Grenades and BulletFx are separately owned. They
share the parser/BVH code, not a single global loaded-map cache. Chams owns its
GPU map buffers. Do not infer that enabling one consumer warms another.

## Entry points, lifecycle and graphics methods

| Source | Methods | Contract |
| --- | --- | --- |
| [main.cpp](../src/main.cpp) | `wmain` | Direct launch, launcher stop-event path and two explicit offline self-test switches |
| [application.h](../src/core/application/application.h) | `Application::Initialize`, `Run`, `Shutdown` | Own startup and idempotent partial/full teardown |
| [application.cpp](../src/core/application/application.cpp) | `MemoryThreadLoop`, `RenderLoop` | Memory acquisition versus frame/input/feature/render ownership |
| [application.cpp](../src/core/application/application.cpp) | `SetGameUpdatesNeeded`, `ProcessInput`, `RecoverRendering`, `ReportPhase` | Wake acquisition, handle menu input, recover graphics and publish launcher status |
| [session.h](../src/launcher/session.h) | `Session::Start`, `Stop`, `Poll` | Own launched process, stop event, Job Object, status and log observation |
| [feature_manager.h](../src/features/feature_manager.h) | `RegisterAll`, `SetEnabled`, `HasEnabledFeatures` | Idempotent factory registration, lazy activation and acquisition demand |
| [feature_manager.cpp](../src/features/feature_manager.cpp) | `UpdateAll`, `RenderAll`, `Quarantine`, `ShutdownAll` | Dispatch enabled features, isolate exceptions, destroy resources before rendering dependencies |
| [feature_base.h](../src/features/feature_base.h) | `IFeature::SetEnabled`, `Initialize`, `OnEnable`, `OnDisable` | Lifecycle transitions; reset transient state and release owned resources |
| [overlay.h](../src/render/overlay/overlay.h) | `Overlay::Create`, `UpdatePosition`, `Destroy` | Track the game window and viewport; distinguish missing window, positioning failure and resize |
| [renderer.h](../src/render/renderer/renderer.h) | `Renderer::Init`, `BeginFrame`, `EndFrame`, `HandleResize`, `Shutdown` | Own DX11 device/swap chain/target and presentation recovery |
| [draw_list.h](../src/render/draw/draw_list.h) | `DrawLine`, `DrawBox`, `DrawCircle`, `AddText` | Reject invalid drawing inputs; require an active ImGui frame |

Feature activation predicates in [ConfigManager::ApplySettings](../src/config/config_manager.cpp):

- ESP instance: player ESP **or** bullet tracers **or** hitmarker.
- Grenades: `settings.grenades.enabled` alone. ESP, Chams, aim and Skins are not prerequisites.
- Skins: any selected knife/finish/agent/glove mode; each mode is independently default-off.

## Acquisition, schemas and immutable state

| Source | Methods/data | Contract |
| --- | --- | --- |
| [process.h](../src/core/process/process.h) | `Process::Attach`, `Detach`, `GetProcessId`, `NtRead` | Process instance and handle lifetime; discard stale identity after restart |
| [memory_manager.h](../src/core/memory/memory_manager.h) | `ReadOptional`, `ReadRaw`, `ReadChain` | Preserve failed acquisition; `Read` zero fallback is unsuitable when zero could be mistaken for real data |
| [offset_file_loader.h](../src/core/sdk/offset_file_loader.h) | `LoadFromCacheDir`, `SaveToCacheDir`, `DownloadFromGitHub` | Read/cache one coherent schema generation; network requests belong to explicit updater paths |
| [offset_parser.h](../src/core/sdk/offset_parser.h) | `OffsetParser::Parse` | Resolve JSON/header field names into an `OffsetSet`; absent optional features do not imply valid layouts |
| [offsets.h](../src/core/sdk/offsets.h) | `HasRequired`, `Offsets::GetSnapshot`, `GetCopy`, `Publish` | Required-core gate and atomic immutable generation publication |
| [updater.h](../src/core/sdk/updater.h) | `UpdateOffsets`, `ForceUpdateOffsets`, `ReloadOffsets`, `Shutdown` | Background job ownership, completion polling and joining before teardown |
| [game_manager.h](../src/core/game/game_manager.h) | `GameManager::Update`, `ClearFrameState`, `PublishFrameState`, `GetSnapshot` | One memory-thread frame, explicit empty invalidation and immutable render publication |
| [game_manager.cpp](../src/core/game/game_manager.cpp) | `UpdateLocalState`, `RebuildPlayers`, `UpdateCombatTelemetry` | Local camera/weapon state, entity capture and shared shot/hit/audio events |
| [game_state_store.h](../src/core/game/game_state_store.h) | `GameStateStore::Publish`, `Load` | Timestamp and atomic `shared_ptr<const GameSnapshot>` handoff |
| [game_snapshot.h](../src/core/game/game_snapshot.h) | `GameSnapshot` | Shared source of matrix, players, local state, map name, telemetry, grenade capture and death events |

`GameManager::EnableBoneRead`, `EnableSkeletonRead`, `EnableChamsRead`,
`EnableWeaponRead` and `EnableGrenadeRead` are independent acquisition demand
flags, assigned from the frame settings in `Application::RenderLoop`.
`EnableWeaponRead` controls remote player weapon labels; it is not the switch for
held-grenade selection. Grenade capture runs in the memory loop with the same
offset copy as the rest of that frame.

### Camera and bone contracts

- `localPos` is pawn origin; it must not substitute for the eye position.
- [ComposeEyePosition](../src/core/game/local_geometry.h) validates origin plus
  captured view offset. [CPlayerPawn::GetCameraPos](../src/core/sdk/entity_classes.h)
  returns an optional, and `localEyeValid` communicates availability explicitly.
- `m_vecViewOffset` is inherited from `C_BaseModelEntity` in the recorded schema.
  Preserve both current and historical spellings when adjusting the parser.
  Do not hardcode the recorded value as a cross-build offset.
- `Entity::bonePositions` and `boneTransforms` retain raw observed slot order.
  `Entity::aimPoints` contains semantic, optional body joints resolved by
  [ChamsPose::ResolveSkeleton](../src/features/chams/chams_pose.h).
- Aim must use `aimPoints`, check the selected point and eye validity, and skip
  unresolved joints. Indexing raw slots as a fixed body layout caused divergence
  from the visual skeleton.
- `ResolveVisualSkeleton` additionally resolves validated joint frames used by
  ESP/head rendering; `BuildAgentSkinMatrices` builds Chams skinning matrices.

See [eye-origin-fix.md](eye-origin-fix.md) for reproduction and tested boundaries.

### Visibility and telemetry meanings

[VisibilityManager](../src/core/game/visibility_manager.cpp) is currently an
unavailable compatibility facade. It does not execute an engine trace.
`Entity::isSpotted` comes from the local slot's spotted-by mask. That whole-entity
signal is distinct from Chams' per-fragment occlusion and CPU ray intersections.

`ShotEvent` is shot-count telemetry with an estimated ray. `BulletTraceEvent`
may carry an observed client impact or a fallback prediction. The
`confirmedImpact` flag does not establish server damage. [ServerHitTracker::Observe](../src/core/game/server_hit_tracker.h)
detects increases in the local server hit count without identifying a victim or
an exact shot. [PlayerDeathTracker](../src/core/game/player_death_tracker.h) feeds
bounded Chams death effects. Preserve these distinctions when adding consumers.

## Shared world geometry methods

| Source | Method | Contract |
| --- | --- | --- |
| [map_geometry.h](../src/core/world/map_geometry.h) | `FindMapAsset` | Validate map filename; search executable ancestors for `_physics.glb`, then `.glb` |
| [map_geometry.cpp](../src/core/world/map_geometry.cpp) | `LoadPhysicsGlb` | Validate GLB v2 chunks/accessors/indices/positions; load Source2Viewer raw Z-up Source units |
| [collision_world.h](../src/core/world/collision_world.h) | `CollisionWorld::Build` | Build cancellable BVH from triangles; invalid input must not retain an old world |
| [collision_world.cpp](../src/core/world/collision_world.cpp) | `Raycast` | Nearest segment/triangle hit, position and source-facing normal |
| [collision_world.cpp](../src/core/world/collision_world.cpp) | `SweepSphere` | Continuous sphere contact against faces, edges and vertices |
| [collision_map.h](../src/core/world/collision_map.h) | `CollisionMap::Update`, `Get`, `Status`, `Reset` | BulletFx asynchronous map ownership; reject cancelled/old results |

`GeometryPurpose::Visibility` excludes mesh names containing `clip`.
`GeometryPurpose::Grenades` retains `grenadeclip` and excludes other clip names.
This name-based classification approximates game collision masks. Node transforms
are intentionally ignored for the specific exported world-physics contract;
this is not a general-purpose transformed glTF scene loader.

Chams rasterizes nearest map `clipW` into R32F with MIN blending; its fragment
shader compares model depth plus configured bias. This is separate from the
CPU collision BVH. Both depend on exported static geometry: doors, destructible
state, smoke and material-specific behavior are not reconstructed automatically.

## Grenade methods and lifecycle

| Source | Method | Contract |
| --- | --- | --- |
| [grenade_reader.h](../src/core/game/grenade_reader.h) | `GrenadeReader::Read`, `Reset` | Capture held/projectile telemetry with availability and completeness flags |
| [active_weapon.h](../src/features/skins/active_weapon.h) | `ResolveActiveWeapon`, `HasActiveWeaponSchema` | Read-only weapon-services selection; full handle/serial validation; legacy fallback only if services schema is absent |
| [grenade_types.h](../src/features/grenades/grenade_types.h) | `FromName`, `Held`, `Projectile`, `Telemetry` | Known grenade kinds, weapon identity, priming/throw state and captured projectile data |
| [prediction.h](../src/features/grenades/prediction.h) | `MakeLaunch` | Valid held state to estimated release position/velocity using loaded map collision |
| [prediction.cpp](../src/features/grenades/prediction.cpp) | `Predict`, `EndLabel` | Bounded flight/contact simulation with explicit termination reasons |
| [preview_history.h](../src/features/grenades/preview_history.h) | `PreviewHistory::Observe`, `Current`, `ReleasedPaths`, `Reset` | Preserve live preview and separate post-release paths; incomplete reads never manufacture a release |
| [grenades.h](../src/features/grenades/grenades.h) | `Grenades::UpdateMap`, `MapReady`, `Update`, `Render`, `OnDisable` | Independent map worker, capture consumption, simulation, rendering and cleanup |

Current accepted behavior:

1. `World > Grenades > Enable Grenades` activates this feature independently.
2. No trajectory/projectile geometry is shown before the current collision map
   is ready. Do not add a collision-free fallback while loading.
3. Held/primed trajectory updates while preparing a throw. The last estimated
   line is retained for 3..5 seconds after release; default 4.
4. `Keep After Throw` persists as `grenades_releaseSeconds`. The old
   `grenades_trailSeconds` key is legacy compatibility data, not the current control.
5. A saved solid path, sampled past projectile trail and dashed future estimate
   are different data. Do not relabel a prediction as observed flight.

Release detection uses positive captured throw time or inferred primed-state
transitions. A cancelled throw can retain the last preview through the inferred
path. Up to eight released paths, 64 projectiles per scan, 128 retained tracks,
256 samples per track and 16 forward-simulated nearby projectiles bound work.
Prediction updates are capped at one per 50 ms; stale snapshots clear visuals.
The solver uses a 1/64-second step, radius 2, four contacts per step and at most
4096 points. Default gravity/speed/elasticity are calibration values, not live
server CVar observations. Detailed limits are in [grenades.md](grenades.md).

## Bullet-effect methods

| Source | Method | Contract |
| --- | --- | --- |
| [bullet_tracers.h](../src/features/esp/bullet_tracers.h) | `BulletFx::System::Update`, `Consume`, `Render`, `Reset` | Shot/impact reconciliation, IDs, 64-tracer bound and state lifetime |
| [bullet_effects.h](../src/features/esp/bullet_effects.h) | `ResolveSurface` | Map contact and normal; observed penetration endpoints are not snapped to the first earlier wall |
| [bullet_effects.cpp](../src/features/esp/bullet_effects.cpp) | `CalibratedMuzzleOrigin` | Solve current projection for normalized barrel coordinates; visual calibration only |
| [bullet_effects.cpp](../src/features/esp/bullet_effects.cpp) | `Build`, `Draw`, `DrawPreview` | World-space strokes, clipping, ImGui submission and actual style preview |

Styles are Classic/Electric/Helix/Pulse/Ember. Wall effects are matching, Ring,
Electric, Ripple, Starburst or Off. Impact and beam lifetimes are independent.
Wall FX use a tangent basis from the contact normal and sampled support checks.
They are not engine decals or access to the game's depth buffer.

Keep `Tracer::start` for physical intersection and `visualStart` for display.
Muzzle calibration must never change the hit ray. Exact animated muzzle
attachment acquisition is still missing. The initial normalized coordinates
0.63/0.65 and visual depth 20 are synthetic defaults; align the yellow marker
after changing weapon/hand/viewmodel. See [bullet-effects.md](bullet-effects.md).

## Settings, UI and input methods

| Source | Methods | Contract |
| --- | --- | --- |
| [settings.h](../src/config/settings.h) | `CopySettings`, `ReadSettings`, `MutateSettings`, `MutateSettingsVoid` | Copy/read under lock; commit mutations, then apply lifecycle without retaining that lock |
| [config_manager.cpp](../src/config/config_manager.cpp) | `BuildRegistry`, `ClampSettings`, `Save`, `Load`, `LoadDefault`, `ApplySettings` | Registry persistence, validation, atomic save and transactional load before activation |
| [menu.cpp](../src/render/menu/menu.cpp) | Menu render and section dispatch | Visuals/World/Combat/Utilities/Skins/Settings navigation and responsive panels |
| [tab_world.cpp](../src/render/menu/tab_world.cpp) | `RenderTabWorld`, grenade cards | Independent grenade switches, collision status and retention controls |
| [tab_visuals.cpp](../src/render/menu/tab_visuals.cpp) | `RenderTabVisuals`, `RenderTraceCard` | Shot styles, colors and calibrated barrel marker |
| [tab_skins.cpp](../src/render/menu/tab_skins.cpp) | `RenderTabSkins` | Catalog filtering, draft item settings and explicit Apply commits |
| [input_manager.h](../src/input/input_manager.h) | `Poll`, `IsKeyDown`, `CanSendMouse`, `SendMouseDelta`, `ReleaseMouse` | Focus-aware input and synthetic key/button cleanup |
| [input_activity.h](../src/features/input_activity.h) | `InputActivity::Continue`, `NewSample` | Fresh/live/continuous input gate and duplicate-snapshot suppression |
| [aimbot.cpp](../src/features/aimbot/aimbot.cpp) | `Aimbot::Update`, `ResetState`, `SendMouse` | Valid eyes and semantic target; bounded input, smoothing/remainder reset |

For new persisted settings, update the owning config struct, registry, clamps,
UI, lifecycle predicate and save/load test. A menu switch with no consumer is
not a completed feature. Old profile keys and enum IDs must remain compatible
or receive an explicit migration. Save/load evidence is separate from live use.

## Cosmetic method map

The acquisition/visual paths above are read-only. Optional cosmetics have a
separate mutation contract; the project as a whole is not globally read-only.
Do not silently enable cosmetic modes when working on unrelated features.

| Source | Main methods | Ownership |
| --- | --- | --- |
| [skins.h](../src/features/skins/skins.h) | `Skins::Update`, `OnEnable`, `OnDisable`, `Retry`, `Status` | Dispatch the selected independent modes and report shared status |
| [knife_model.h](../src/features/skins/knife_model.h) | `ButterflyModel::Tick`, `TickPaint`, `TickAgent`, `TickGloves`, `Stop` | Historical controller name; all four modes share one pending operation |
| [knife_model.cpp](../src/features/skins/knife_model.cpp) | Profile/binding resolution, dispatch and completion polling | Process/module/schema identity, bounded SDL queue, result/resource lifetime |
| [weapon_inventory.h](../src/features/skins/weapon_inventory.h) | Inventory acquisition helpers | Owned weapon membership and serial validation |
| [knife_inventory.h](../src/features/skins/knife_inventory.h) | `FindHolsteredKnife`, `CompatibleKnifeSubclass` | Supported stock/target identity and equipped-weapon constraints |
| [knife_model_program.h](../src/features/skins/knife_model_program.h) | `BuildButterflyModelProgram` | Fixed guarded knife operation; model precedes native subclass/HUD notification |
| [skin_call_program.h](../src/features/skins/skin_call_program.h) | `QueueSkinProgram` | Fixed generated main-thread scheduling/callback program and completion marker |
| [glove_state.h](../src/features/skins/glove_state.h) | Glove capture/confirmation helpers | Living pawn's embedded glove item and refresh evidence |
| [cosmetic_catalog.h](../src/features/skins/cosmetic_catalog.h) | Catalog interface | Validate local metadata, definitions and image references |

Detailed ABI/call sequences and exact-client static provenance already live in
[skin-methods.md](skin-methods.md) (including glove evidence)
and [skins-main-thread-2000952.md](skins-main-thread-2000952.md). Keep them linked
rather than duplicating native signatures/RVAs here. A returned native call and
attribute readback do not establish rendered acceptance. The recorded user
confirmation concerns Butterfly in one session, not every cosmetic mode/item.

## Test selection and diagnosis

| Change area | Named CTest checks |
| --- | --- |
| Eye/pose/aim | `cs2overlay.local_geometry`, `cs2overlay.chams_pose`, `cs2overlay.input_features` |
| Grenade acquisition/history/render | `cs2overlay.grenade_reader`, `cs2overlay.grenade_lifecycle`, `cs2overlay.grenade_physics`, `cs2overlay.hud_behavior` |
| Tracers and impact FX | `cs2overlay.bullet_effects`, `cs2overlay.config_validation` |
| Snapshot/presentation | `cs2overlay.game_state_store`, `cs2overlay.frame_presentation` |
| Offset/profile parsing | `cs2overlay.offset_parser`, `cs2overlay.config_validation`, `cs2overlay.skins_config` |
| Cosmetic controller | `cs2overlay.active_weapon`, `cs2overlay.weapon_inventory`, `cs2overlay.skin_patch`, `cs2overlay.skin_call`, `cs2overlay.knife_model`, `cs2overlay.glove_state` |
| UI/catalog/launcher | `cs2overlay.skin_browser`, `cs2overlay.cosmetic_catalog`, `cs2overlay.appearance`, `cs2overlay.launcher_session` |
| Input transport | `cs2overlay.input_manager` |

List current tests with `ctest --test-dir build -C Release -N`. Select a subset
with `-R`; run the full suite when shared headers/lifecycle/geometry change.
The following optional commands do not launch CS2:

```powershell
& .\build\tests\Release\cs2overlay_grenade_tests.exe .\assets\maps
& .\build\bin\Release\cs2overlay.exe --self-test-chams-maps
& .\build\tests\Release\cs2overlay_bullet_effects_tests.exe .\build\bullet-effects-preview\gallery.png
```

`--self-test-skins` is the retained artistic preview check, not a test of the
live native cosmetic application. No other self-test CLI switch should be
invented from an old document.

| Symptom | First discriminating check |
| --- | --- |
| New build appears unchanged | Compare installed and compiled EXE SHA256; close the old overlay and refresh the installed copy |
| Tracers at feet / aim above target | Inspect parsed inherited view offset, `localEyeValid`, semantic `aimPoints`; run local-geometry regression |
| Beam misses the visible barrel | Align calibrated muzzle marker; exact animation tracking is still missing |
| Grenade switch on but no line | Wait for `MapReady`; inspect map name/asset status, `heldSchemaAvailable`, `heldReadComplete`, active-weapon handle and eye validity |
| Held grenade recognized but no prediction | Check launch validation/contact, current map and configured physics; do not silently substitute an uncollided path |
| Released line vanishes on weapon switch | Check primed/throw metadata, completeness flag and `PreviewHistory`; do not clear all history when held state becomes empty |
| Cosmetics paused | Preserve status/client identity, examine the exact-client profile and pending operation before Retry |

For any live defect, retain build hash, profile, viewport, map, exact toggle state,
failure stage and a capture. Synthetic inputs are valuable regression fixtures,
but cannot replace a live alignment or server-outcome observation.

## Safe continuation checklist

Read `git status --short` and the affected sources before editing; preserve unrelated work and verify the current branch before committing. Keep
acquisition, prediction and drawing separate; invalidate stale data explicitly.
Preserve resources until their asynchronous consumers finish, including failure
and shutdown paths. Add new implementations to CMake, connect config and entry
points, then verify reachable behavior. Update this guide and the relevant
feature report when method contracts change. Record what was actually tested
in [HANDOFF.md](HANDOFF.md), including missing live prerequisites.

## Asset-independent test and map maintenance

The HUD regression creates/removes its own PID-specific synthetic map; Mirage
and the local game-derived asset pack are not CI prerequisites. The shared
`tests/physics_glb_fixture.h` also supplies parser/clip fixtures. Python 3.10+
is required when building tests; the new packer checks use only its standard
library. `cs2overlay.map_packer` invokes the production C++ loader comparator
as an independent check of generated GLBs. See [assets.md](assets.md) for the
packing workflow, preserved geometry contract and source/installed resources.
