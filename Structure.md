# Structure And Engineering Rules For `cs2overlay`

This file is the source of truth for the current project layout, runtime model, config rules, render pipeline, and feature boundaries.

Updated 2026-12-12. For a method-by-method continuation reference and current
validation state, read [Development](docs/DEVELOPMENT.md),
[Handoff](docs/HANDOFF.md) and the [documentation index](docs/README.md).
The tree below is a condensed ownership map, not an exhaustive generated listing;
use `rg --files src` for the live file inventory.

Current scope: the telemetry path reads the game process. The optional `Skins`
feature owns separate mutation handles and one bounded SDL main-thread operation
for its enabled knife/finish/agent/glove mode. The scalar writer is retained as a
tested utility; it is not the selected native-profile fallback. The project is
not globally read-only.
See [the current skinchanger record](docs/skins-main-thread-2000952.md); a build or local ABI
fixture does not establish game-build compatibility or correct animations.

Update this file whenever any of the following change:
- folder ownership or subsystem boundaries
- startup or shutdown flow
- process attach or detach behavior
- config persistence or feature enable wiring
- snapshot or telemetry publication
- renderer, overlay, or menu architecture
- runtime assets used by features

## 1. Project Layout

```text
cs2overlay/
|-- CMakeLists.txt
|-- Structure.md
|-- README.md
|-- docs/
|   `-- butterfly.md
|-- build.bat
|-- .editorconfig
|-- .gitignore
|-- .gitmodules
|-- assets/
|   |-- player_preview/
|   |   |-- tm_phoenix.glb
|   |   |-- ctm_sas.glb
|   |   `-- agent variants...
|   |-- launcher/
|   |   `-- bluebackground.jpg
|   |-- skin_preview/
|   |   `-- ak47.glb, m4a1s.glb, glock.glb (optional legacy previews)
|   `-- maps/
|       |-- de_mirage_physics.glb
|       `-- <mapname>_physics.glb...
|-- build/
|   `-- Release/
|       |-- cs2overlay.exe
|       |-- GenesisLauncher.exe
|       |-- cs2overlay.log
|       |-- imgui.ini
|       |-- cache_offsets/
|       |   `-- generation-*/
|       |       `-- offsets.json, client_dll.json
|       `-- configs/
|-- external/
|   `-- imgui/
|-- scripts/
|   |-- import_skin_previews.py
|   |-- inspect_skin_schema.py
|   |-- inspect_cosmetic_calls.py
|   `-- mutate_signature.ps1
|-- tests/
|   |-- CMakeLists.txt
|   |-- appearance_tests.cpp
|   |-- active_weapon_tests.cpp
|   |-- weapon_inventory_tests.cpp
|   |-- skin_schema_inspector_tests.py
|   |-- skin_call_program_tests.cpp
|   |-- chams_pose_tests.cpp
|   |-- frame_presentation_tests.cpp
|   |-- game_state_store_tests.cpp
|   |-- knife_model_tests.cpp
|   |-- launcher_session_tests.cpp
|   |-- offset_parser_tests.cpp
|   |-- skin_patch_tests.cpp
|   `-- skins_config_tests.cpp
`-- src/
    |-- main.cpp
    |-- launcher/
    |   |-- main.cpp
    |   |-- session.cpp/.h
    |   `-- chrome.h
    |-- ui/
    |   |-- appearance.cpp/.h
    |   `-- glass.cpp/.h
    |-- config/
    |   |-- config_manager.cpp
    |   |-- config_manager.h
    |   `-- settings.h
    |-- core/
    |   |-- constants.h
    |   |-- application/
    |   |   |-- app_state.h
    |   |   |-- application.cpp
    |   |   `-- application.h
    |   |-- game/
    |   |   |-- game_manager.cpp
    |   |   |-- game_manager.h
    |   |   |-- game_manager_getters.cpp
    |   |   |-- game_snapshot.h
    |   |   |-- game_state_store.cpp
    |   |   |-- game_state_store.h
    |   |   |-- grenade_reader.cpp/.h
    |   |   |-- local_geometry.h
    |   |   |-- player_death_tracker.h
    |   |   |-- server_hit_tracker.h
    |   |   |-- visibility_manager.cpp
    |   |   `-- visibility_manager.h
    |   |-- math/
    |   |   |-- math.cpp
    |   |   `-- math.h
    |   |-- world/
    |   |   |-- map_geometry.cpp/.h
    |   |   |-- collision_world.cpp/.h
    |   |   |-- collision_map.cpp/.h
    |   |   `-- vector_math.h
    |   |-- memory/
    |   |   |-- memory_manager.h
    |   |   |-- pattern_scanner.cpp
    |   |   `-- pattern_scanner.h
    |   |-- process/
    |   |   |-- module.cpp
    |   |   |-- module.h
    |   |   |-- process.cpp
    |   |   |-- process.h
    |   |   |-- stealth.cpp
    |   |   `-- stealth.h
    |   |-- utils/
    |   |   `-- frame_pacer.h
    |   `-- sdk/
    |       |-- entity.h
    |       |-- entity_classes.h
    |       |-- offset_applier.cpp
    |       |-- offset_applier.h
    |       |-- offset_file_loader.cpp
    |       |-- offset_file_loader.h
    |       |-- offset_loader.cpp
    |       |-- offset_loader.h
    |       |-- offset_parser.cpp
    |       |-- offset_parser.h
    |       |-- offsets.cpp
    |       |-- offsets.h
    |       |-- structs.h
    |       |-- updater.cpp
    |       `-- updater.h
    |-- features/
    |   |-- feature_base.h
    |   |-- feature_frame.h
    |   |-- feature_manager.cpp
    |   |-- feature_manager.h
    |   |-- aimbot/
    |   |   |-- aimbot.cpp
    |   |   |-- aimbot.h
    |   |   `-- aimbot_config.h
    |   |-- bomb/
    |   |   |-- bomb.cpp
    |   |   |-- bomb.h
    |   |   `-- bomb_config.h
    |   |-- chams/
    |   |   |-- chams.cpp
    |   |   |-- chams.h
    |   |   |-- chams_pose.cpp/.h
    |   |   |-- chams_shaders.h
    |   |   `-- chams_config.h
    |   |-- debug_overlay/
    |   |   |-- debug_overlay.cpp
    |   |   |-- debug_overlay.h
    |   |   `-- debug_overlay_config.h
    |   |-- esp/
    |   |   |-- esp.cpp
    |   |   |-- esp.h
    |   |   |-- bullet_effects.cpp/.h
    |   |   |-- bullet_tracers.cpp/.h
    |   |   `-- esp_config.h
    |   |-- grenades/
    |   |   |-- grenades.cpp/.h
    |   |   |-- grenades_config.h
    |   |   |-- grenade_types.h
    |   |   |-- prediction.cpp/.h
    |   |   `-- preview_history.h
    |   |-- misc/
    |   |   |-- misc.cpp
    |   |   |-- misc.h
    |   |   `-- misc_config.h
    |   |-- radar/
    |   |   |-- radar.cpp
    |   |   |-- radar.h
    |   |   `-- radar_config.h
    |   |-- rcs/
    |   |   |-- rcs.cpp
    |   |   |-- rcs.h
    |   |   `-- rcs_config.h
    |   |-- sound_esp/
    |   |   |-- sound_esp.cpp
    |   |   |-- sound_esp.h
    |   |   `-- sound_esp_config.h
    |   |-- skins/
    |   |   |-- skins.cpp/.h
    |   |   |-- skins_config.h
    |   |   |-- skin_patch.cpp/.h
    |   |   |-- active_weapon.cpp/.h
    |   |   |-- weapon_inventory.cpp/.h
    |   |   |-- skin_call_program.cpp/.h
    |   |   |-- skin_image.cpp/.h
    |   |   |-- knife_inventory.cpp/.h
    |   |   |-- knife_model.cpp/.h
    |   |   `-- knife_model_program.cpp/.h
    |   `-- triggerbot/
    |       |-- triggerbot.cpp
    |       |-- triggerbot.h
    |       `-- triggerbot_config.h
    |-- input/
    |   |-- input_manager.cpp
    |   |-- input_manager.h
    |   `-- keybinds.h
    |-- render/
    |   |-- model_preview.cpp/.h
    |   |-- draw/
    |   |   |-- draw_list.cpp
    |   |   `-- draw_list.h
    |   |-- menu/
    |   |   |-- menu.cpp
    |   |   |-- menu.h
    |   |   |-- menu_theme.cpp
    |   |   |-- menu_theme.h
    |   |   |-- player_preview.cpp/.h
    |   |   |-- tab_legit.cpp
    |   |   |-- tab_legit.h
    |   |   |-- tab_misc.cpp
    |   |   |-- tab_misc.h
    |   |   |-- tab_settings.cpp
    |   |   |-- tab_settings.h
    |   |   |-- tab_skins.cpp/.h
    |   |   |-- tab_visuals.cpp
    |   |   |-- tab_visuals.h
    |   |   |-- tab_world.cpp
    |   |   |-- tab_world.h
    |   |   |-- ui_components.cpp
    |   |   `-- ui_components.h
    |   |-- overlay/
    |   |   |-- overlay.cpp
    |   |   `-- overlay.h
    |   `-- renderer/
    |       |-- frame_presentation.h
    |       |-- imgui_manager.cpp
    |       |-- imgui_manager.h
    |       |-- renderer.cpp
    |       `-- renderer.h
    `-- utils/
        |-- logger.cpp
        |-- logger.h
        `-- string_utils.h
```

## 2. Entry Points

There are two executables:

- `GenesisLauncher.exe` starts at `src/launcher/main.cpp` and uses
  `src/launcher/session.cpp` to manage the overlay process through a Job Object.
- `cs2overlay.exe` starts at `src/main.cpp`, which constructs `Core::Application`.
- `src/core/application/application.cpp` owns initialization and runtime loops.

Direct launch and launcher-managed launch share the same overlay startup path.
That path must keep these responsibilities aligned:
- stealth setup
- offset update startup behavior
- process attach and detach
- overlay, renderer, and ImGui startup
- feature registration
- config load
- cleanup on failure

Do not add a second startup path without documenting ownership and shutdown semantics.

## 3. Runtime Model

The overlay has a render loop and a memory thread, plus separately owned offset
jobs and map-loading/BVH workers. Optional cosmetic modes share a single pending
operation: a scheduler dispatches a fixed callback through SDL to the game main
thread. That mutation path is not a telemetry producer. See
[the cosmetic execution contract](docs/skin-methods.md).

### Render Thread

Owned by:
- `Core::Application::RenderLoop()`

Responsibilities:
- Windows message pump
- input polling and hotkeys
- menu toggle and close handling
- capture one immutable game snapshot and one settings copy per render frame
- feature `UpdateAll()`
- overlay move and resize tracking
- frame begin and end
- feature rendering
- ImGui rendering
- FPS pacing and VSync toggling

Rules:
- synthetic mouse input and key state queries stay here
- feature `Update(frame)` is render-thread logic
- feature `Update(frame)` and `Render(frame, drawList)` consume the same
  `FeatureFrame`; ordinary render features must not reload mutable game or
  config state independently
- `Skins` is a scoped exception: its mutation operations acquire a current
  immutable offset set and re-read live transaction preconditions through
  their own bound handles; those values are not published as game snapshots
- Butterfly completion is polled without waiting on the render thread; the
  status describes a returned model call, not observed rendering in CS2
- frame pacing uses `Core::FramePacer` (`core/utils/frame_pacer.h`):
  high-resolution waitable timer plus 1ms system timer resolution; frames that
  overrun their budget yield instead of sleeping an extra scheduler tick
- the swap chain is a two-buffer blt-model for the layered overlay:
  `DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH`, `BufferCount = 2`, and
  `DXGI_SWAP_EFFECT_DISCARD`; there is no `SetMaximumFrameLatency` or
  `Renderer::WaitForFrameLatency()` call
- device loss and failed presents are detected through `FAILED(result)` on
  `Present` and logged by `Renderer::EndFrame()`; `Application::RenderLoop`
  calls `RecoverRendering()` when `EndFrame()` fails. `EndFrame()` presents
  through `FramePresentation::ShouldPresent()` and can skip a frame when
  neither drawing nor a pending clear is set

### Memory Thread

Owned by:
- `Core::Application::MemoryThreadLoop()` (started as a member thread by `Application::Run()`)

Responsibilities:
- process retry and reattach
- memory reads
- entity reconstruction
- local player state collection
- bomb state collection
- combat telemetry collection
- immutable frame snapshot publication
- UPS pacing (via `Core::FramePacer`, same high-resolution timer as the render
  thread)

Rules:
- telemetry memory traversal belongs here and uses the read attachment
- optional cosmetic writes and model-call allocations belong to the separate
  `Skins` lifecycle; do not extend the general `MemoryManager` read interface
  into a shared write or execution backend
- if process or offsets become invalid, publish empty state instead of leaving stale state alive
- `Application::~Application()` is the final ownership boundary and must call
  the idempotent shutdown path even when `Run()` was never entered

## 4. Core Runtime Data Model

### `GameSnapshot`

`Core::GameManager` does not expose live mutable render buffers.

Cross-thread state is published as an immutable `std::shared_ptr<const GameSnapshot>`.

Current snapshot contents include:
- `viewMatrix`
- `players`
- local player spatial state
- explicit `localEyeValid`; unavailable eyes never become pawn-origin aiming data
- local angles, shoot angle, and aim punch
- local shots fired
- local team, scope state, crosshair, and pawn
- bomb info
- current `mapName` and independent `grenades` capture/completeness metadata
- local weapon name and range
- raw bullet impacts
- `frameTimeSeconds`
- combat telemetry:
  - `shotEvents`
  - `bulletTraceEvents`
  - `hitEvents`
- `movementAudioEvents`
- per-entity raw `boneTransforms` (up to `SDK::kWorldModelPoseSize`)
- per-entity semantic optional `aimPoints`, resolved independently of raw slot order

Rules:
- never add a new render-visible gameplay field as a hidden global if it belongs in the frame snapshot
- render-side code must consume snapshots or thin getters over snapshots
- do not return mutable references to internal vectors
- ordinary render features must not call `MemoryManager` directly; expensive
  telemetry reads belong to the memory thread. `Skins` owns only the live
  reads required to validate its bounded mutation transaction
- public render-side `GameManager` getters must never resolve handles or read live
  process memory; publish required values in `GameSnapshot` instead

### Combat Telemetry

Combat-adjacent features now share one event model.

Produced by `GameManager::UpdateCombatTelemetry()`:
- `ShotEvent`
- `BulletTraceEvent`
- `HitEvent`
- `MovementAudioEvent`

Consumed by:
- `ESP` bullet tracers
- `ESP` hitmarker
- `Sound ESP`

The hitmarker updates when the local pawn's server hit counter increases.
The counter cannot identify a victim or an individual shot. Target-health
correlation still supplies estimated hit styling for tracers.

Rules:
- new combat-visual features should prefer telemetry events over ad-hoc render-thread heuristics
- if event retention windows change, review tracer, hitmarker, and sound behavior together

## 5. Core Modules

### `src/config/`

Files:
- `config_manager.cpp/.h`
- `settings.h`

Responsibilities:
- own the global settings object
- serialize and deserialize profiles
- apply feature enable state
- expose thread-safe read and mutate helpers

Current behavior:
- configs live under `build/Release/configs/` next to the executable output
- `Config::ReadSettings`, `CopySettings`, `MutateSettings`, and `MutateSettingsVoid` are the supported access patterns
- runtime-only UI state does not belong in persisted config
- independent default-off modes persist through `skinchanger_butterfly`,
  `skinchanger_enabled`, `skinchanger_agents_enabled` and `skinchanger_gloves_enabled`
- `ApplySettings()` activates `Skins` when any of the four switches is true;
  profiles also store per-definition finishes, both team agents and glove settings
- profile loading initializes the candidate `skins` config to defaults before
  reading its keys, so absent legacy-profile keys cannot inherit enabled writes

Critical rules:
- every persistent setting must be added to `BuildRegistry()`
- adding a field to `settings.h` without registry wiring breaks persistence
- UI writes must go through the thread-safe config mutation path

### `src/core/process/`

Responsibilities:
- find and attach `cs2.exe`
- validate handle lifetime
- detach cleanly
- module base lookup
- stealth behavior
- open separate cosmetic-operation handles with creation-time validation
  against the current read attachment; model-call rights are requested only
  for the Butterfly path

Critical rules:
- never retain stale handles across a restart
- if process death is detected, clear process state immediately
- attach retry must let the overlay survive a CS2 restart

### `src/core/game/`

Responsibilities:
- build one coherent frame from memory
- manage local player state
- rebuild player list
- publish snapshot
- generate combat telemetry

Current behavior:
- `GameManager::Update()` runs only on the memory thread
- telemetry and player state are rebuilt each update
- `PublishFrameState()` creates the immutable snapshot consumed by render features
- `VisibilityManager` is an unavailable compatibility facade; it performs no engine trace
- player spotted state comes from the local slot's spotted-by mask
- local eyes require a validated inherited `C_BaseModelEntity::m_vecViewOffset`
- `grenade_reader` acquires selected-grenade state through weapon services,
  independently of player-weapon labels or cosmetic feature activation

Critical rules:
- invalid backend data must result in empty publication, not stale publication
- if new gameplay data is shared with render code, add it to `GameSnapshot`
- avoid reintroducing cross-thread raw references

### `src/core/sdk/`

Responsibilities:
- load, parse, validate, and publish offsets
- expose typed wrappers for game objects
- define shared SDK structs used by memory and render code

Current offset model:
- parsed into `SDK::OffsetSet`
- atomically published through `SDK::Offsets`
- copied at the beginning of `GameManager::Update()`

Offset inputs:
- cached JSON lives in `build/Release/cache_offsets/`
- GitHub download is the fallback source

Critical rules:
- if a field is used by wrappers or features, it must exist in `OffsetSet`
- `dwEntityList`, `dwLocalPlayerPawn`, and `dwViewMatrix` remain minimum viable offsets
- hot offset refresh must not mutate global offsets in place

### `src/core/memory/`

Responsibilities:
- validated `Read<T>()`
- optional reads
- raw reads
- chain reads

Critical rules:
- default values from failed reads must always be treated as suspect by callers
- do not spam hot-path logging from here
- `Process::NtRead` caches a per-thread duplicated read handle between attach
  generations; do not reintroduce per-read DuplicateHandle/CloseHandle calls
- process liveness probes are rate-limited (see `Process::GetProcessId`)

## 6. Feature Layer

Shared files:
- `feature_base.h`
- `feature_manager.cpp/.h`

Current registered features:
- ESP
- Chams
- Aimbot
- Triggerbot
- Misc
- Bomb
- Grenades
- Radar
- DebugOverlay
- RCSSystem
- SoundEsp
- Skins

Feature manager behavior:
- registration is factory-based
- `RegisterAll()` is idempotent
- instances are lazy-created when config enables them
- storage is private; configuration uses the `SetEnabled()` facade
- `UpdateAll()` and `RenderAll()` pass a shared per-frame context containing the
  immutable `GameSnapshot` and settings copy

Critical rules:
- every new feature must be registered in `FeatureManager::RegisterAll()`
- every enable flag must be reflected in `ConfigManager::ApplySettings()`
- if a feature has persistent settings, they must be in config registry and menu UI
- exceptions are isolated per feature; a failed feature is quarantined without
  terminating the render loop
- mutable runtime state belongs to the feature instance, not file-static storage;
  reset transient input and animation state in lifecycle hooks

### `ESP`

Responsibilities:
- boxes, labels, health, snap lines
- rounded skeleton
- off-screen indicators
- bullet tracers
- five animated tracer styles, map-clipped predicted endpoints and surface-aligned impacts
- hitmarker

Current behavior:
- tracers and hitmarker are telemetry-driven
- `esp/bullet_tracers` owns shot/impact reconciliation and independent lifetimes;
  observed impact endpoints take precedence over later fallback predictions
- `esp/bullet_effects` builds world-space beam, lightning, helix, pulse, ember,
  ring, ripple and starburst geometry; wall effects use the raycast surface normal
- `core/world/collision_map` loads the Chams occluder selection asynchronously;
  `CollisionWorld::Raycast` supplies contact position/normal through the BVH
- Shot Effects can enable the ESP feature instance independently of player boxes
- see `docs/bullet-effects.md` for static-geometry limits and verification commands
- combat visual state is stored on the feature instance, not in render-local statics

### `Sound ESP`

Responsibilities:
- world-space sound wave rendering for movement audio

Current behavior:
- consumes `movementAudioEvents`
- uses snapshot `frameTimeSeconds`
- no longer relies on `ImGui::GetTime()` for animation timing

### `Chams`

Responsibilities:
- load and cache skinned GLB meshes from `assets/player_preview` by side and model name
- load the current map's collision GLB from `assets/maps/<mapname>_physics.glb`
- upload meshes and map geometry to DX11
- use the model resource name and body bone positions published in each player snapshot
- build skinning matrices
- depth-test the agent meshes against each other in the overlay
- rasterize map collision depth once per frame and color each Chams fragment from
  the per-fragment visible/occluded test
- queue and flush custom mesh draws

The side defaults are `tm_phoenix.glb` (T) and `ctm_sas.glb` (CT).
GLB joints bind to the tracked body bones by name. Joints without a
tracked counterpart inherit their closest tracked ancestor's transform.
Chams checks the shared Animgraph 2 world-model rig, the GLB joint order
and the legacy pose order against the torso and limb chains. It preserves
valid live rotations and repairs individual stale joints using the resolved
parent and any usable joint positions. Optional finger and gear joints are
checked against the repaired parent. A pose without trusted torso anchors
or sufficient consistent limb samples is skipped.

Map occlusion:
- `snapshot.mapName` is read from `matchmaking.dll` (`dwGameTypes + 0x120`,
  CUtlString data at `+4`) and sanitized before it is used as a filename.
- Map GLB `POSITION` values are already Source units with Z up; node conversions
  are ignored so geometry stays in the same world space as player positions.
- The map depth pass uses the game `viewMatrix`, writes positive `clipW` into an
  R32F target with MIN blending, and Chams compares each fragment's `clipW`
  against that buffer. `Occlusion Bias` compensates for surface co-planarity.
- With map occlusion enabled and a loaded map, the per-fragment result selects the
  team visible or hidden color. Without a map asset (or with the option off), the
  spotted/visible-check state remains the fallback selector.

Critical rules:
- do not assume arbitrary game bone memory layouts without verifying against the project’s current `BoneData` usage
- if chams data becomes invalid, skip the draw instead of pushing garbage matrices to GPU

### `Grenades`

- `core/game/grenade_reader` captures held throw state and known grenade
  projectiles through optional schema fields on the memory thread.
- `GameSnapshot::grenades` publishes immutable capture results and availability
  flags; the feature never reads process memory from rendering.
- `core/world/map_geometry` is the canonical Source2Viewer physics-GLB parser
  shared with Chams. Grenades retain grenadeclip meshes; Chams skips clip meshes.
- `core/world/collision_world` builds a BVH and sweeps a sphere against triangle
  faces, edges and vertices.
- `features/grenades/prediction` contains approximate launch and bounce physics.
- `features/grenades/grenades` owns asynchronous map loading, held preview,
  projectile markers, fading observed trails and dashed future paths.
- `preview_history` retains the last estimated line during preparation and for
  3..5 seconds after release (default 4); it survives the resulting weapon switch.
- the grenade feature waits for its own current-map collision mesh; no
  collision-free loading fallback is used and ESP/Chams are not prerequisites.
- `World > Grenades` configures the feature; `grenades_*` profile keys persist it.

See `docs/grenades.md` for limits, data contracts, build commands and verification.

### `Skins`

Files and ownership:

- `skins.cpp/.h`: feature lifecycle, shared status access and coordination of
  four independent modes through one bounded cosmetic controller
- `skins_config.h`: default-off switches and per-weapon parameter values
- `cosmetic_catalog.cpp/.h`: validated offline catalog and team/model lookup;
  `cosmetic_definitions.h` is generated from that catalog by the importer
- `agent_model_program.cpp/.h`: fixed local-player model call with queued
  team/life guards, using the existing SDL/SetModel bindings
- `glove_state.cpp/.h`: read-only embedded-glove capture and native attribute
  readback, including consumed refresh flags and incomplete-read handling
- `skin_patch.cpp/.h`: retained scalar-transaction utility and schema validation;
  its rollback tests do not describe rollback of native engine state
- `active_weapon.cpp/.h`: read-only active-weapon acquisition through weapon
  services, full handle/serial validation and legacy-pointer compatibility;
  a failed services capture never falls back to the legacy pointer
- `weapon_inventory.cpp/.h`: read-only capture of owned weapon slots, bounded
  to 64; checks chunk roots, full serials, duplicate handles and capture changes;
  revalidates membership before each parameter mutation
- `knife_inventory.cpp/.h`: bounded inventory traversal, full handle/serial
  checks, holstered-knife selection and numeric/classname stock-token recognition;
  definition 59 accepts the user-observed `609768950` token for `weapon_knife_t`
- `knife_model.cpp/.h`: current-client native bindings, SDL exports, one shared
  knife/paint/agent/glove queue, readback, attempt limits and target-resource lifetime
- `knife_model_program.cpp/.h`: data-only construction of the fixed model-call
  program; SetModel precedes native subclass/HUD notification, with identity and
  equipment checks after each mutating engine call
- `skin_call_program.cpp/.h`: fixed native paint/glove operations and main-thread
  callback/scheduler programs; root/identity guards execute inside the callback
- `skin_image.cpp/.h`: bounded mapped-PE identity and non-forwarded export lookup

Current behavior:

- the left-sidebar `Skins` page has a catalog browser with 2,309 local item
  images, search/filter/favorites, an item
  settings panel and independent knife/finish/agent/glove switches; it has no 3D preview
- Butterfly targets the default CT/T knife or an existing Butterfly definition
  by default for old profiles; the image browser can choose all 20 supported
  knife definitions and waits until another weapon is active
- its model path retains the supplied archive's item-data calls; the native
  OnSubclassIDChanged callback replaces the incompatible older subclass binding
- all four modes execute through SDL_RunOnMainThread with wait_complete=true; the
  worker calls SDL only, and the callback checks SDL_IsMainThread before writes
- paint attributes are set by the native item setter, with game-owned allocation;
  the native per-item material-clear/regeneration sequence requires no client patch
- `glove_state.cpp/.h` captures the pawn's embedded item and checks its native
  attribute list; the glove callback initializes the chosen type and requests
  `m_bNeedToReApplyGloves`, without using weapon fallback fields on the pawn
- Original selections remain enabled with paint zero, so the paint callback
  clears an existing custom finish rather than just stopping future updates
- it validates inventory identity and the reference function candidate before
  dispatch; those checks do not prove compatibility or engine thread safety
- successful paint readback and returned native calls are distinct from verified
  visual material/HUD/animation outcomes. The user confirmed successful knife
  model replacement on 2026-12-12; separate HUD-icon, individual animation,
  weapon-finish and lifecycle checks remain not run. The completion status
  `Native subclass/HUD notification and model update returned on the main thread.
  Check deploy and inspect.` is informational, not an error
- the parameter writer updates owned AK-47, M4A1-S and Glock-18 instances,
  and now all 55 firearm/knife definition slots in the generated catalog,
  including holstered items; it reacquires pawn, entity system and ownership
  inside each queued callback. The current native profile rejects unsupported
  PE identities/schema values; the older active-only utility is not a fallback
- disabling stops new work and does not restore an already changed model
- an unresolved call retains its 8 KiB code/result allocation; it is never freed
  merely because a wait timed out or the scheduler stopped. SDL-return confirmation
  is required before release. Overlay exit can retain that one allocation until
  target-process exit. Retry is remembered while a callback is pending

The current source methods, call order, configuration, failure handling and
verification commands are maintained in [docs/skin-methods.md](docs/skin-methods.md).
The catalog/UI and glove evidence are recorded in [docs/skin-library.md](docs/skin-library.md)
and [docs/glove-application.md](docs/glove-application.md).
The later agent report and its unresolved evidence are reconciled in
[docs/butterfly-research.md](docs/butterfly-research.md).
The installed-client static inspection and remaining integration blockers are
recorded in [docs/skins-main-thread-2000952.md](docs/skins-main-thread-2000952.md).
Earlier source snapshots remain in `docs/skins-2000952.md` and `docs/butterfly.md`.

## 7. Render Layer

### `src/render/overlay/`

Responsibilities:
- locate CS2 window
- create layered transparent overlay
- track game window move and resize

Critical rules:
- `Create()` must not leak registered classes on failure
- `Destroy()` must be safe after partial init
- `UpdatePosition()` must tolerate CS2 disappearing

### `src/render/renderer/`

Responsibilities:
- DX11 device and swap chain
- render target lifecycle
- resize handling
- VSync state

Current behavior:
- `Renderer` uses `ComPtr`
- `HandleResize()` recreates the render target after a successful
  `ResizeBuffers`; on failure it reports `false` and `Application::RenderLoop`
  tears down and recreates renderer + ImGui together
- `GetDevice()` and `GetContext()` are also used by `Chams` (which holds its
  own `ComPtr` references)

Critical rules:
- partial init failures must be safe to retry
- custom GPU features must preserve and restore render state if they touch DX11 state directly

### `src/render/menu/`

Responsibilities:
- top-level menu
- six sidebar destinations: `Visuals`, `World`, `Combat`, `Utilities`, `Skins`,
  `Settings`
- reusable UI components
- config management UI

Current architecture:
- left nav rail
- the workspace contains settings cards; `Visuals > Players` can show an
  optional player preview pane
- `tab_visuals.cpp` owns player ESP, skeleton and effects/Chams controls
- `tab_world.cpp` owns radar, sound ESP and alerts
- `tab_legit.cpp` owns Aimbot, Triggerbot and Recoil controls under `Combat`
- `tab_misc.cpp` owns the crosshair utility
- `tab_skins.cpp` owns Butterfly and the older weapon-parameter controls, with
  no preview subtab

Critical rules:
- menu controls and config registry must evolve together
- keep persistent feature settings out of ad-hoc UI locals
- prefer compact, grouped controls over explanatory filler text

## 8. Input Layer

Files:
- `input_manager.cpp/.h`
- `keybinds.h`

Responsibilities:
- key polling
- one-frame pressed detection
- synthetic mouse deltas and clicks

Critical rules:
- key access must remain bounds-checked
- input helpers remain render-thread only

## 9. Build And Runtime Paths

### Build And Data Inputs

Build products are written to `build/bin/Release/`; CMake installation copies
the executables and applicable assets to `build/Release/`. The source-backed
reference inspection under `build/reference/` is not a runtime dependency.

Runtime offset inputs are loaded or refreshed under:

```text
build/Release/cache_offsets/
```

### Runtime Outputs

Runtime expects:

```text
build/Release/configs/
build/Release/cs2overlay.exe
build/Release/GenesisLauncher.exe
build/Release/assets/launcher/bluebackground.jpg
```

### Assets

Runtime `Chams` assets are loaded from:

```text
assets/player_preview/
assets/maps/
```

Map files are exported from each map VPK with Source2Viewer CLI:

```text
Source2Viewer-CLI.exe -i <map>.vpk -f "maps/<map>/world_physics.vmdl_c" \
  -o <map>.glb --gltf_export_format glb --gltf_export_extras
```

The extractor writes `<map>.glb` (empty world model wrapper) and
`<map>_physics.glb` (collision geometry). Only the `_physics.glb` file is
required at runtime; the loader also accepts `<map>.glb` as a fallback.

Run the installed `cs2overlay.exe --self-test-chams-maps` to load the map
geometry on Direct3D 11 WARP and compare both color settings on one SAS model
partially obscured by a wall on Mirage. The test runs without starting CS2.

The earlier standalone AK-47, M4A1-S and Glock-18 artistic preview code remains
in the repository but is not exposed by the current `Skins` page. Its profile
keys and optional assets are retained for compatibility. Generate those assets using
`python scripts/import_skin_previews.py <Source2Viewer-CLI.exe> <pak01_dir.vpk>`.
CMake installs the three GLBs under `assets/skin_preview`. The installed
`cs2overlay.exe --self-test-skins` compares all four finishes for each weapon
offscreen on Direct3D 11 WARP.
That preview test does not exercise Butterfly, target execution or CS2 models.

If mesh filenames or asset folder structure change, update:
- the feature loader in `src/features/chams/chams.cpp`
- this document

### `build.bat`

Responsibilities:
- locate CMake and CTest, falling back to a default install path when
  neither is on PATH
- configure CMake for Release, enabling tests and disabling binary mutation,
  re-configuring with --fresh when the existing cache points elsewhere
- build the Release configuration
- run the Release tests through CTest
- copy local offset cache files into the runtime cache directory
- install the executable and agent assets into the Release prefix
- install map collision GLBs from `assets/maps` when present
- verify the catalog, side defaults and source GLBs are present after installation

`build.bat --no-pause` supports unattended build/test/install and asset checks.
The obsolete `GenesisLauncher.exe --self-test-scene-preview` invocation was
removed in the earlier functional stability pass. The script does not open the
interactive launcher. Explicit equivalent commands are in
[README.md](README.md#build).

## 10. Current Constraints

- runtime integration still requires a real CS2 session; the 24 currently
  registered checks cover parsers, state/math, grenade capture/history/rendering,
  bullet effects, launcher/appearance, configuration, input and local cosmetic fixtures
- exact animated muzzle acquisition is missing; tracer barrel alignment currently
  uses manual normalized-screen calibration without changing the physical hit ray
- the local ABI fixture executes only against synthetic objects in its own
  process; it does not establish a valid engine ABI or correct knife animations
- the SDL queue ABI and native call sites have local/static checks. Safe timing
  within a game/render frame, live object lifetimes, HUD/animations and target
  rendering remain unverified; see `docs/skins-main-thread-2000952.md`
- the optional binary mutation step is disabled by default because it breaks reproducible builds
- offset files are still external inputs
- final visual correctness of `Chams` depends on mesh export quality and bone mapping quality
- map occlusion depends on exported collision geometry and does not account for
  transparent or gameplay-specific visibility blockers

These are reasons to centralize and document behavior carefully, not reasons to duplicate logic.

## 11. Mandatory Engineering Rules

### Startup And Shutdown

- every early return after successful process attach must detach
- every early return after overlay creation must destroy the overlay
- every early return after partial renderer creation must call renderer shutdown
- `main.cpp` and `Core::Application::Initialize()` must follow the same cleanup contract

### Process Recovery

- CS2 restart is a normal runtime event
- losing the process must clear published runtime state
- reattach must replace old handles, not stack on top of them

### Config Safety

- loading missing `default` may fall back to defaults
- loading missing non-default config should fail explicitly
- broken config content must not leave partially applied state
- successful `Load()`, `Save()`, and `LoadDefault()` must clear `LastError`

### Snapshot Publication

- render-visible state must be published explicitly as empty when invalid
- do not interpret "no new data" as "keep stale render state"
- cross-thread mutable references are banned

### UI And Registration

- feature registration must stay idempotent
- UI and persistence must stay in sync
- if a feature appears in the menu, its enable logic must be consistent with `ApplySettings()`

## 12. Checklist For Future Changes

### If you add a new config field

- add it to the correct config struct
- add it to `BuildRegistry()`
- wire it into menu UI if user-facing
- choose and document the default

### If you add a new feature

- add the feature files
- register it in `FeatureManager::RegisterAll()`
- wire enable state into `ConfigManager::ApplySettings()`
- add persistent settings to config registry if needed
- update this file if the feature changes subsystem boundaries

### If you change `GameManager`

- verify invalid data publishes empty snapshot
- verify new shared state belongs in `GameSnapshot`
- verify telemetry producers and consumers still agree on timing windows

### If you change renderer or overlay init

- inspect every failure path
- ensure partially created resources are released
- verify retries remain safe
- verify custom DX11 features still restore pipeline state

### If you change `Chams`

- verify mesh asset path still resolves
- verify map asset path and map-name plumbing still resolve
- verify GLB loader assumptions still match the exported models
- verify bone mapping assumptions still hold
- if deformation math changes, test both T and CT meshes

### If you change `Skins`

- keep knife, finish, agent and glove switches independent and default-off
- update `OffsetSet`, parsing, configuration registry and diagnostics together
- validate inventory identity again before a mutation and distinguish missing
  data from a successful empty inventory
- preserve resources until any dispatched call has definitely finished
- update the source/build provenance and unresolved compatibility conditions
- separate synthetic/local tests from target attach, execution and visual results
- update `docs/skin-methods.md`, the affected evidence guide and the user-facing
  workflow in `README.md`; preserve earlier reports as historical evidence

## 13. Documentation Rule

If any of the following change, update this file in the same task:
- folder layout
- startup or shutdown flow
- process lifecycle
- config persistence or enable wiring
- snapshot or telemetry architecture
- menu architecture
- renderer or overlay behavior
- assets required by runtime features
