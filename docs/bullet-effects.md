# Bullet tracers and surface impacts

Open **Visuals > Players > Shot Effects**, enable **Bullet Tracers**, and select a
style. The effect controls are also available without enabling Player ESP.
The live style preview uses the same geometry builder as the overlay.

**Calibrated Muzzle Origin** changes only the visible beam start. Expand
**Align barrel marker** and adjust **Muzzle Horizontal/Vertical** until the yellow
marker sits on the barrel tip. Coordinates are normalized to the game viewport
and saved with the profile. This is a user-calibrated visual origin, not a live
engine attachment. The default 0.63/0.65 position is an approximation; weapon,
hand, viewmodel FOV/offset and animation changes can require recalibration.
Scoped shots use the viewport center. If calibration is disabled, beams start
at the captured eye position. Collision queries always use the physical eye ray,
so visual calibration cannot move an impact onto a different wall.

| Tracer style | Beam | Match Tracer impact |
| --- | --- | --- |
| Classic | Straight illuminated line | Expanding concentric ring |
| Electric | Animated jagged bolt, white core and short branches | Branching electrical discharge along the wall |
| Helix | Two moving strands around the shot line | Three expanding ripples |
| Pulse | Moving bright segments | Three expanding ripples |
| Ember | Main line with drifting orange sparks | Radial starburst |

**Impact Effect** can override the matching effect with Ring, Electric, Ripple or
Starburst, or turn the surface effect off. Beam, accent and impact colors,
thickness, glow, animation speed, beam lifetime, impact radius and impact lifetime
are independently configurable and saved in the existing JSON profiles. Radius
is in Source units; line thickness is in screen pixels. Settings use the existing
`esp_bulletTracer*` keys plus `esp_bulletImpactStyle` and `esp_bulletImpactLife`.

## Geometry and evidence

`core/world/collision_map` asynchronously loads the current Source2Viewer physics
GLB through the shared parser and builds a BVH. It uses the same **Visibility**
geometry selection as Chams, excluding clip meshes. `CollisionWorld::Raycast`
returns the nearest triangle intersection and a normal facing the ray source.
It is a segment query against static triangles, not a game-engine trace.

`features/esp/bullet_tracers` consumes the existing immutable shot/impact telemetry.
The feature never reads process memory from rendering. A predicted shot is
clipped to the nearest map surface. A supplied `confirmedImpact` event is treated
as an observed client endpoint, preserving possible penetration through earlier
surfaces. Only a surface within 12 units of that endpoint can host its wall FX.
A later fallback event cannot overwrite the observed endpoint.

`derived:` a contact reconstructed from static map geometry is a prediction,
even when the shot event itself is observed. `confirmedImpact` describes the
existing client capture contract; it does not prove a server-authorized hit or
damage. This feature adds no new process offsets and no game-memory writes.

`features/esp/bullet_effects` builds the five beams and wall effects in world space.
Wall rings and electrical branches use two tangent vectors perpendicular to the
surface normal, lifted 0.25 units toward the viewer-facing side. Surface segments
are retained only when probes at their endpoints and midpoint find a matching
nearby plane. This suppresses drawing across unsupported wall edges; it is a
sampled support check rather than exact decal clipping. Near-plane and viewport
clipping run before submitting lines to ImGui.

Without loaded map geometry, beams remain available and a status message names
the missing/loading map. Wall FX are suppressed rather than placed on a guessed
camera-facing plane. Turning **Map Surface Impacts** off disables map clipping
and wall FX. Dynamic doors, breakables, player collision and material penetration
are not reconstructed from a static GLB. This system neither reads the game's
depth buffer nor guarantees that every decorative strand is occluded by live
game geometry.

Each instance retains at most 64 tracers, and each geometry build emits at most
768 strokes. Shot IDs deduplicate repeated telemetry. Map/pawn changes, time
rollback, disable and a snapshot older than 250 ms clear transient state.
Impact effects expire independently of beam lifetime.

## Build, run and verification

Working directory:
`C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

```powershell
cmake -S . -B build -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build build --config Release -j 4
ctest --test-dir build -C Release --output-on-failure
& .\build\tests\Release\cs2overlay_bullet_effects_tests.exe .\build\bullet-effects-preview\gallery.png
& .\build\bin\Release\cs2overlay.exe
```

The disconnected option requires the existing populated nlohmann/json dependency;
omit it for an initial dependency download. The application executable is
`build/bin/Release/cs2overlay.exe`. Start the existing launcher or that executable,
then enable **Visuals > Players > Bullet Tracers**.

`synthetic:` `tests/bullet_effects_tests.cpp` uses two constructed wall planes and
shot events. It checks nearest/two-sided/missed/invalid raycasts, clipping to a
wall, observed penetration endpoints, late fallback ordering, five styles,
surface tangent alignment, independent expiration, missing surface handling and
stale-frame cleanup. The same executable renders a D3D11 WARP gallery of the real
effect geometry and exports PNG readback. The gallery is an offline render,
not an authentic gameplay capture. Configuration tests exercise save/load,
malformed settings and independent activation while Player ESP is off.

For live acceptance, use a local practice map with the matching GLB. Fire at a
flat wall, floor, corner and penetrable surface; compare observed endpoint and
effect orientation. Change maps, disable/re-enable effects and disconnect to
check cleanup. Live alignment and actual game captures require a running CS2
session and were not performed by the offline suite.

## Recorded verification, 2026-12-12

| Check | Status | Observed result |
| --- | --- | --- |
| Release build | passed | `cmake --build build --config Release -j 4`, exit 0; application and tests built with the existing VS 2022 x64 configuration |
| Offline behavioral suite | passed | `ctest --test-dir build -C Release --output-on-failure`, 21/21 tests passed in 14.66 seconds |
| Effect rendering | passed | D3D11 WARP PNG readback at 1100x980; all five style rows visually inspected in `build/bullet-effects-preview/gallery.png` |
| Profile save/load | passed | Style, impact choice, accent color and lifetime survived round trip; tracer-only activation enabled the feature while Player ESP remained off |
| Static whitespace | passed | `git diff --check`, exit 0 |
| Live CS2 alignment | not run | Requires a matching running game and practice-map shots |
| Live gameplay performance | not run | No FPS/latency claim is made from the offline gallery |

Source implementation and offline checks are complete. Live compatibility and
alignment remain untested. The only rendered evidence is the synthetic gallery;
no game process was started for these checks.
