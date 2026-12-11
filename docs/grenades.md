# Grenade preview and tracking

Open **World > Grenades** and enable **Enable Grenades**. The feature is off by
default. Settings and colors are saved in the existing JSON profiles under
`grenades_*` keys.

- **Throw Preview** draws a solid approximate trajectory while holding a grenade.
  Before pulling the pin it shows a full throw. While primed, it uses the captured
  throw strength, camera angles, eye position and player velocity.
- **Flying Grenades** draws a marker and name at each captured projectile.
- **Observed Trails** draws sampled past positions while a projectile is active
  and retains its final trail for **Keep After Throw** after it disappears.
- **Predicted Flight** draws a dashed forward simulation from captured position
  and velocity. Forward simulation is limited to the nearest 16 projectiles;
  markers and trails support 64 projectiles per scan and 128 retained tracks.
- **Bounce Markers** marks predicted contacts. An endpoint label distinguishes
  a fuse estimate, resting position, fire impact, blocked simulation and the
  configured prediction horizon.
- **Names and Status** includes missing-map, missing-schema and incomplete-scan
  messages. Turning labels off also hides these messages.

The feature is independently enabled by `grenades.enabled`: Player ESP, Chams,
aim assist and the skin system can all remain off. It owns its own map-loading
and memory-read activation. **No trajectory or projectile geometry is drawn until
the current map collision mesh is ready.** There is no collision-free fallback.
During loading the feature waits; missing/invalid geometry remains a named
status instead of an invented trajectory.

While the grenade is primed, the preview follows the captured eye position,
angles and throw strength. Releasing it saves the last estimated path for
**Keep After Throw**, default 4 seconds and configurable from 3 to 5 seconds.
This retained solid line is a saved prediction, separate from the sampled flight
trail and dashed forward prediction. It does not disappear when the active
weapon changes after a throw. Only the last 0.75 seconds fade out. At most eight
released preview paths are retained. The older `grenades_trailSeconds` profile
key is retained for compatibility; the runtime retention control is now
`grenades_releaseSeconds`.

## Geometry and physics contract

`core/world/map_geometry.cpp` is shared with Chams. It accepts Source2Viewer
`world_physics` GLB v2 exports, keeping raw Z-up Source units and deliberately
ignoring the exporter node conversion. It validates chunk/accessor/index bounds
and finite positions. Visibility skips mesh names containing `clip`; grenade
collision keeps names containing `grenadeclip` and skips other clip meshes.
This name-based classification is an approximation of game collision masks.

The grenade feature loads `assets/maps/<map>_physics.glb`, falling back to
`<map>.glb`, through the executable's ancestor directories. File loading and BVH
construction run on a worker. Map changes invalidate old geometry and tracks;
completed work for an old map is discarded. BVH construction supports
cancellation. Shutdown retains the worker's resources until it finishes; reading
and parsing a file already in progress may complete before cancellation.

The BVH accelerates continuous sphere sweeps against triangle faces, finite
edges and vertices. Radius is 2 Source units. Simulation uses seconds, Source
units and a 1/64-second integration step, with at most four contacts per step
and 4096 path points. Gravity integration is analytic between contacts;
collision time within a step is approximated along its displacement chord.

`synthetic:` default calibration is gravity 320 u/s², full throw speed 675 u/s
and bounce elasticity 0.45. Strength scales speed by `0.3 + 0.7 * strength`;
player velocity contributes 1.25 times its captured value. Throw pitch uses the
legacy ten-degree adjustment. HE/flash fuse estimate is 1.5 seconds; fire grenade
fuse estimate is 3.5 seconds and a surface within 30 degrees of horizontal ends
the fire trajectory. These are explicit approximation parameters, not values
measured from the running game. Gravity, speed and elasticity can be calibrated
in the menu. A projectile's unknown age does **not** produce a fabricated fuse
countdown: its dashed path ends at contact/rest or the configured horizon.

Static collision cannot reproduce moving doors, players, breakables, water,
material-dependent restitution/friction, server CVar changes, sub-tick release
timing or the game's exact grenade hull. A preview is an estimate, not proof of
the server's eventual detonation position. Observed trails are samples of client
positions; no server outcome is inferred from them.

## Acquisition

`core/game/grenade_reader.cpp` is called by the memory update loop using the same
offset generation as the rest of that frame. Immutable `GameSnapshot::grenades`
is the only input to rendering. No process access occurs in feature rendering.
Projectile discovery is bounded to the reported highest entity index, maximum
32767, at most once per 50 ms. Entity chunks use the project's existing 512-slot,
0x70-stride table contract. This existing runtime layout still requires validation
on the user's game build.

Optional field names are resolved from the loaded client schema, with no new
hardcoded schema offsets:

| Producer | Required fields |
| --- | --- |
| offsets.json, client.dll | `dwGameEntitySystem`, `dwGameEntitySystem_highestEntityIndex` |
| CEntityInstance / CEntityIdentity | `m_pEntity`, `m_designerName` |
| CGameSceneNode | `m_vecAbsOrigin` |
| C_BaseCSGrenade | `m_flThrowStrength`, `m_bPinPulled` |
| C_BaseCSGrenade (optional release signal) | `m_fThrowTime` |
| C_BaseCSGrenadeProjectile | `m_flSpawnTime`, `m_vInitialPosition`, `m_bExplodeEffectBegan` |
| C_SmokeGrenadeProjectile | `m_bSmokeEffectSpawned` (optional additional retirement signal) |

Existing base-entity and player fields provide scene node, velocity, origin,
view offset and angles. Held-grenade acquisition uses the read-only active-weapon
resolver through `m_pWeaponServices` / `m_hActiveWeapon` with full handle/serial
validation. `m_pClippingWeapon` is used only when the services schema is absent;
a failed services capture never falls back to a potentially stale clipping
pointer. This reader does not depend on the Skins feature being enabled.
Designer names must identify
known grenade types; dropped weapons are excluded from projectile capture.
Failed required reads suppress the dependent launch/projectile. Scan failure
clears the current projectile collection instead of reusing it as a new capture.
Identity/spawn checks prevent mixing different projectile lifetimes; past trails
expire independently. A snapshot older than 250 ms clears visual state.

Release retention uses the captured positive `m_fThrowTime`, a primed-to-unprimed
transition or a completed active-weapon switch/disappearance after priming. The
last two are inferred release transitions and can also preserve a preview after
a cancelled throw. They do not prove that a real projectile was created. Failed
weapon reads are marked incomplete and never manufacture a release event.

`observed:` field names were checked on 2026-12-12 against the
[cs2-dumper client schema](https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/client_dll.json)
and [global offset schema](https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/offsets.json).
These upstream files do not establish compatibility with the user's running
build. Numerical grenade defaults are consistent with this
[published mechanics reference](https://memorin.app/mechanics), but have not been
validated here against authentic gameplay captures.

## Build and verification

Run from `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay` with VS 2022 x64
C++ tools, a Windows SDK and CMake installed:

```powershell
cmake -S . -B build
cmake --build build --config Release -j 4
ctest --test-dir build -C Release --output-on-failure
& .\build\tests\Release\cs2overlay_grenade_tests.exe .\assets\maps
& .\build\bin\Release\cs2overlay.exe --self-test-chams-maps
```

When nlohmann/json is already populated locally, configuration can use
`-DFETCHCONTENT_FULLY_DISCONNECTED=ON`. The test suites cover analytic flight,
sphere contacts/overlap/edges/vertices, bounces, termination, malformed geometry,
clip filtering, synthetic memory failures, missing schema, projectile retirement,
profile save/load and ImGui marker/trail state. The map argument additionally
parses each real GLB and constructs its BVH. Chams' WARP self-test checks the
shared geometry path without launching CS2.

The runnable build is `build/bin/Release/cs2overlay.exe`. Launch it normally, or
use the existing launcher, then enable **World > Grenades**. For a live acceptance
check, compare full, half and underhand throws against recorded trajectories on
a local practice map, including a wall, an edge and a resting grenade. Confirm
that changing maps and disconnecting clear old previews, and changing weapons
after a primed throw preserves the released line for the configured duration.
Live acceptance and visual alignment require the running game;
offline tests cannot establish them.

## Recorded verification, 2026-12-12

Working directory for every command below:
`C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

| Stage/check | Status | Observed result |
| --- | --- | --- |
| Configure | passed | `cmake -S . -B build -DFETCHCONTENT_FULLY_DISCONNECTED=ON`; VS 2022 generator, SDK 10.0.26100.0 |
| Build | passed | `cmake --build build --config Release -j 4`; application and test executables built |
| Schema regression rebuild | passed | `cmake --build build --config Release --target cs2overlay_offset_tests -j 4` |
| Behavioral run, synthetic/offline | passed | `ctest --test-dir build -C Release --output-on-failure`: 20/20 passed, including physics, reader, configuration and HUD checks |
| Real map parsing and BVH construction | passed | `build/tests/Release/cs2overlay_grenade_tests.exe assets/maps`: 26 maps, 22,647,238 retained triangles |
| Shared Chams path, D3D11 WARP | passed | `build/bin/Release/cs2overlay.exe --self-test-chams-maps`: all 26 maps loaded; Mirage 8,834 visible and 4,755 hidden pixels; without map 13,589 visible and zero hidden |
| Static whitespace check | passed | `git diff --check` exited zero |
| Live grenade trajectory comparison | not run | Requires a running matching CS2 build, local practice throws and recorded positions |
| Actual menu/overlay visual alignment | not run | ImGui geometry tests passed; no screenshot or live viewport comparison was captured |

Two initial MSBuild invocations stopped producing output in the restricted
execution environment and were interrupted. The recorded successful build used
the approved local build invocation. No game process was started by these checks.

## Hold/release and independent activation verification

The subsequent lifecycle fix was built on 2026-12-12 with
`cmake --build build --config Release -j 4` — **passed**. Updated HUD/schema
checks were rebuilt with
`cmake --build build --config Release --target cs2overlay_hud_behavior_tests cs2overlay_offset_tests -j 4`
— **passed**. `ctest --test-dir build -C Release --output-on-failure` then passed
**24/24 tests in 15.53 seconds**.

- `grenade_reader`: **passed**, synthetic active weapon found through services
  with a zero clipping pointer, throw state captured, failed reads and recycled
  handles rejected.
- `grenade_lifecycle`: **passed**, continuous priming for ten synthetic seconds,
  release-time geometry freeze, exact 3/4/5-second expiry, repeated-state
  deduplication, read-failure handling and reset.
- `hud_behavior`: **passed**, actual ImGui lines produced by the Grenades feature
  with all other features off, waiting before map readiness, independent Mirage
  geometry load, held preview and retained post-release path. Synthetic launch
  positions are used; this is not a gameplay capture.
- `config_validation`: **passed**, independent master activation and saved
  `grenades_releaseSeconds` survived profile save/load.

`observed:` the existing active schema generation `generation-4356437-0` contains
`C_BaseCSGrenade::m_fThrowTime` (`0x1F68`), `m_bPinPulled` (`0x1F63`),
`C_BasePlayerPawn::m_pWeaponServices` (`0x12F0`) and
`CPlayer_WeaponServices::m_hActiveWeapon` (`0x60`). These are recorded cache
observations, not hardcoded offsets or live-build compatibility claims.

The tested application is copied to `build/Release/cs2overlay.exe`; its SHA256
was compared with the built executable and matched. The previous installed
version is preserved as `build/Release/cs2overlay.before-grenade-lifecycle-fix.exe`.
For rollback, close the overlay and copy that backup over `cs2overlay.exe`.
Live grenade trajectory comparison remains **not run** and requires a matching
running CS2 practice session.
