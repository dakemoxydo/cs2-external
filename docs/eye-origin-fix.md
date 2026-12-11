# Eye origin, semantic aim joints and tracer start

## Diagnosis

`observed:` the offset parser searched `C_CSPlayerPawn` and `CBaseModelEntity`
for `m_vecViewOffset`. The actual saved client schema declares the inherited field
on `C_BaseModelEntity`. Neither searched class supplied it. The former
`CPlayerPawn::GetCameraPos()` returned pawn origin whenever this offset was zero,
silently converting missing camera data into a feet-level position.

The saved source is
`build/Release/cache_offsets/generation-4356437-0/client_dll.json`, JSON path
`client.dll.classes.C_BaseModelEntity.fields.m_vecViewOffset`. On 2026-12-12,
the corrected parser and cache integration check observed `0xF60` for that
generation. The number is recorded evidence only and is not hardcoded into the
implementation. The class ownership is also present in the
[upstream schema](https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/client_dll.json).

`derived:` both shot rays and aim consumed this wrong eye position. A level
target at `(1000, 0, 64)` requires zero pitch from eyes at `(0, 0, 64)`; the
feet-origin calculation requests an upward pitch of approximately 3.66 degrees.
This reproduces the direction of the reported above-head aim and feet-origin
tracers without claiming a live gameplay reproduction.

## Changes

- JSON and header parsing now include `C_BaseModelEntity` while preserving the
  historical class spelling.
- `GetCameraPos()` returns an optional validated eye position. Missing, failed,
  nonfinite or zero-height view-offset reads cannot become valid feet-origin
  data. The sanity envelope is 8..128 units vertically and +/-32 horizontally;
  this is a validation envelope, not a replacement standing/crouch height.
- `GameSnapshot::localEyeValid` explicitly communicates availability. Aim and
  tracer update paths require it. New shot rays are not fabricated when it is
  false. Grenade launch capture uses the same eye-position composition check.
- Acquisition publishes `Entity::aimPoints` through the same skeleton-order
  resolver used by visual skeletons. Aim indexes these semantic joints instead
  of treating raw pose slots as fixed body indices. Unresolved target joints are
  skipped. Jitter varies smoothing instead of adding height to the target.
- Tracers retain their physical ray start for map contact tests and a separate
  calibrated visible start for rendering. `CalibratedMuzzleOrigin()` solves the
  current view-projection rows for normalized barrel coordinates at a synthetic
  visual depth of 20 units. Camera yaw/FOV/aspect therefore do not turn a fixed
  screen calibration into a world-axis offset.

## Muzzle limitation

The current external acquisition path has no verified live muzzle attachment
transform. **Calibrated Muzzle Origin** is a useful visual alignment mechanism,
but it does not track the barrel's animation automatically. Its initial screen
coordinates `(0.63, 0.65)` are synthetic defaults. Use **Visuals > Players > Shot
Effects > Align barrel marker** to align the marker with the barrel tip and save
the profile. Recalibrate after changing weapon, hand or viewmodel settings.
An exact animated barrel-origin integration remains **missing** until a matching
attachment transform and its runtime contract have been acquired and validated.
No attachment index, native engine function or unknown layout was invented.

## Verification commands

Working directory:
`C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

```powershell
cmake --build build --config Release -j 4
ctest --test-dir build -C Release --output-on-failure
$cache = Join-Path (Get-Location) 'build/Release/cache_offsets'
$generation = (Get-Content (Join-Path $cache 'active.txt') -Raw).Trim()
& .\build\tests\Release\cs2overlay_local_geometry_tests.exe `
  (Join-Path $cache "$generation/offsets.json") `
  (Join-Path $cache "$generation/client_dll.json")
```

The local-geometry suite provides synthetic process reads and never attaches to
a game. It exercises inherited-field parsing, standing/crouch eye heights,
failed/missing/zero/nonfinite reads, header compatibility and the pitch defect.
Input-feature tests use a raw head slot deliberately displaced above the resolved
head and require no vertical correction for a head at eye level. Bullet-effect
tests check calibrated projection under camera rotation/aspect, invalid matrices
and independence of the visual origin from surface intersection. Configuration
tests verify calibration survives a profile save/load round trip.

Build and offline checks do not prove live alignment. The next live check is to
stand and crouch on a local practice map, aim at a stationary head and fire at a
wall while checking the barrel marker. Exact dynamic muzzle tracking requires
the externally supplied/observed attachment contract described above.

## Recorded verification, 2026-12-12

| Check | Status | Result |
| --- | --- | --- |
| Release build | passed | `cmake --build build --config Release -j 4`, exit 0 |
| Regression suite | passed | `ctest --test-dir build -C Release --output-on-failure`: 23/23, 14.15 seconds |
| Cached schema integration | passed | local-geometry executable with the active cache paths observed view-offset `0xF60` |
| Eye/aim regression | passed | synthetic standing/crouch, invalid reads and level-head target cases |
| Muzzle projection and profile round trip | passed | rotated projection, independent hit ray, saved normalized calibration |
| Static whitespace | passed | `git diff --check`, exit 0 |
| Live game alignment | not run | Requires a running matching CS2 and practice shots |
| Automatic animated muzzle attachment | blocked | Missing verified live attachment transform and contract |

The built executable is copied to `build/Release/cs2overlay.exe` for the existing
launcher; copy verification compares SHA256 with `build/bin/Release/cs2overlay.exe`.
The prior installed executable is preserved at
`build/Release/cs2overlay.before-eye-origin-fix.exe`. To restore it, close the
overlay and copy that backup over `build/Release/cs2overlay.exe`.
