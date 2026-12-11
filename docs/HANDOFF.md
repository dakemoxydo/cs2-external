# Current project handoff

Recorded 2026-12-12, Europe/Moscow. This is a continuation checkpoint, not a
substitute for inspecting newer workspace edits. Start with
[DEVELOPMENT.md](DEVELOPMENT.md) for source methods and ownership and
[README.md](README.md) for the documentation index.

## Accepted requirements and current behavior

| Area | Source delivery | Accepted behavior / remaining limits |
| --- | --- | --- |
| Grenade trajectory | complete | Independent of ESP/Chams/aim/Skins; waits for loaded current-map geometry; no collision-free loading fallback |
| Held/released preview | complete | Follows preparation/priming and retains the last estimated path for 3..5 seconds after release, default 4 |
| Flying grenade display | complete | Sampled trails and dashed future estimates are separate; final trail survives projectile disappearance for configured retention |
| Bullet styles and wall FX | complete | Classic/Electric/Helix/Pulse/Ember with matching or independently selected surface effects |
| Eye/aim coordinate repair | complete | Inherited view offset parsed, failed reads no longer become feet, aim consumes semantic joints |
| Automatic animated muzzle origin | missing | Current implementation provides manual normalized screen calibration, not a live engine attachment |
| Live grenade/aim/tracer alignment evidence | missing | Requires a matching running CS2 session and concrete captures; offline fixtures are insufficient |

The latest steering explicitly rejected a free-flight preview while a map is
loading. Preserve the readiness gate in both grenade update and rendering.
Do not make another visual feature an activation prerequisite. The last retained
solid line is a saved prediction; an inferred release can also preserve it after
a cancelled primed throw. Do not describe that line as an observed projectile.

## Source navigation for recent work

- [grenade_reader.cpp](../src/core/game/grenade_reader.cpp): uses the existing
  read-only weapon-services resolver, captures priming/throw metadata and
  exposes separate availability/completeness flags.
- [grenades.cpp](../src/features/grenades/grenades.cpp): own asynchronous map
  load, strict readiness gate, preview/flight rendering and lifecycle cleanup.
- [preview_history.h](../src/features/grenades/preview_history.h): hold/release
  history, 3..5-second expiry, repeated-state deduplication and reset.
- [prediction.cpp](../src/features/grenades/prediction.cpp): bounded map-collision
  simulation; requires a nonempty collision world.
- [local_geometry.h](../src/core/game/local_geometry.h),
  [entity_classes.h](../src/core/sdk/entity_classes.h),
  [offset_parser.cpp](../src/core/sdk/offset_parser.cpp): eye-position validity
  and inherited-schema repair.
- [game_manager.cpp](../src/core/game/game_manager.cpp),
  [game_snapshot.h](../src/core/game/game_snapshot.h),
  [entity.h](../src/core/sdk/entity.h): immutable grenade/eye state and semantic aim points.
- [bullet_tracers.cpp](../src/features/esp/bullet_tracers.cpp),
  [bullet_effects.cpp](../src/features/esp/bullet_effects.cpp): event reconciliation,
  surface effects and separate physical/visual beam origins.
- [config_manager.cpp](../src/config/config_manager.cpp),
  [tab_world.cpp](../src/render/menu/tab_world.cpp),
  [tab_visuals.cpp](../src/render/menu/tab_visuals.cpp): persistence, independent
  activation and user controls.

Cosmetic work also exists in this shared tree. Its current method reference is
[skin-methods.md](skin-methods.md); earlier Butterfly-only notes do not supersede
the newer queue/profile implementation. Preserve those and all other unrelated
workspace edits.

## Latest recorded validation

Working directory for commands:
`C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

| Check | Status | Recorded evidence |
| --- | --- | --- |
| Release build | passed | `cmake --build build --config Release -j 4`, exit 0 |
| Updated HUD/schema build | passed | `cmake --build build --config Release --target cs2overlay_hud_behavior_tests cs2overlay_offset_tests -j 4`, exit 0 |
| Full offline behavioral suite | passed | `ctest --test-dir build -C Release --output-on-failure`: 24/24, 15.53 seconds |
| Grenade hold/release | passed | Continuous synthetic holding, exact 3/4/5-second expiry, deduplication and read-failure cases |
| Independent geometry/rendering | passed | Real Mirage GLB load and ImGui paths with every other feature disabled; no drawing before readiness |
| Active-weapon capture | passed | Synthetic services-only grenade selection with absent clipping pointer, serial validation and throw metadata |
| Profile persistence | passed | Retention and muzzle calibration save/load; grenade-only lifecycle activation |
| Installed executable | passed | Copied to normal launcher directory; SHA256 matches compiled output |
| Live grenade/tracer/aim run | not run | Needs actual matching game, local practice actions and captures |
| Automatic muzzle attachment check | blocked | No acquired, verified live attachment-transform contract |
| Protection response | not exercised | No protection/stealth outcome is inferred from these checks |

The documentation-only update subsequently inspected sources, listed the 24
registered checks with `ctest --test-dir build -C Release -N` and re-read both
EXE hashes. It did not rebuild, launch the game or repeat behavioral tests.
Documentation static validation **passed**: a local Python check resolved 139
relative links across the five updated navigation/reference documents, checked
34 named source methods, verified balanced fenced blocks and matched the method
guide's test table to all 24 registered CTest names. An extended pass resolved
all 186 relative links across the project documentation. `git diff --check` for
the edited documents exited zero.
The earlier map inventory/BVH and Chams WARP observations remain in
[grenades.md](grenades.md); those stages were not repeated solely to edit docs.

## Artifacts and rollback

`observed:` compiled and installed EXE SHA256 at this checkpoint:

```text
D6495A339A3A34B057A479E647DAC5292E8F0144CF107ECA79F6A962F27BB602
```

- Built: `build/bin/Release/cs2overlay.exe`.
- Installed: `build/Release/cs2overlay.exe`, beside the normal launcher.
- Previous release: `build/Release/cs2overlay.before-grenade-lifecycle-fix.exe`.
- Older eye-origin backup: `build/Release/cs2overlay.before-eye-origin-fix.exe`.
- Offline effect gallery: `build/bullet-effects-preview/gallery.png`.

Close the overlay before replacing its executable. Restore a named backup only
after choosing the intended version; keep profiles, assets and offset caches.
Recompute hashes if sources/binaries changed after this checkpoint. The tree has
many modified/untracked files and no task commit was created. Do not use a reset
or clean operation to reconstruct this state.

## Next discriminating operations

For further live work, first reproduce using the installed EXE and record its
hash, profile and map. With only Grenades enabled, wait for map readiness, then
capture full/half/underhand preparation and release; verify line retention and
separate predicted versus observed flight. If nothing appears, inspect
`heldSchemaAvailable`, `heldReadComplete`, active handle/serial, eye validity and
map asset status before changing physics constants.

For exact animated barrel alignment, acquire the muzzle attachment's identity,
transform, lifetime, coordinate space and projection on the matching game build.
The current manual calibration does not supply that contract. For aim, compare
the resolved semantic head and eye position against the same captured frame.
Do not tune a fixed vertical offset to hide a schema or rig-order failure.

All documentation requested in the current task is complete. There is no
background monitoring, scheduled job, pending build or requested live launch.
