# Glove diagnostic sessions

The earlier read-only diagnostic package collected state for the first-person
glove problem. Visible acceptance comes from the user's report. Screenshots,
video capture and rendered-image comparisons are not part of this workflow.

The installed package now includes the [native bodygroup repair](glove-bodygroup-repair-2026-12-12.md)
with diagnostics-only OFF. The explicit ON commands below reproduce the earlier
read-only baseline; they do not exercise the new glove application method.
The user has now confirmed the glove change worked. The linked repair record
preserves the successful live-session prefix and the exact implementation.

The user reports that repeated glove applications progressively slow weapon
animations. observed earlier source behavior: glove Apply invoked the shared cosmetic
Retry, and that Retry reset the remembered knife state/application budget as
well as the glove state. derived: a glove application can therefore trigger
another knife model/subclass update. Whether this explains the animation
slowdown is not established by the available logs.
The latest implementation uses category-specific Apply masks, so glove Apply
no longer requests that knife reset.

## Diagnostic build behavior

`CS2OVERLAY_COSMETIC_DIAGNOSTICS_ONLY=ON` prevents all four cosmetic modes from
dispatching changes. The controller opens its diagnostic process handle with
query/read/synchronize rights; its write and dispatch entry points also reject
operations. Apply/Retry starts a 30-sample window at one snapshot per second.
It does not change item attributes or restart knife/glove/agent models in this
build. Other overlay features retain their own settings.

This is a diagnostic collection build, not a confirmed glove fix. The CMake
option defaults to OFF for normal source builds; the local diagnostic package
is deliberately configured ON. `--diagnostic-info` reports the mode compiled
into the installed controller without starting the overlay or accessing CS2.

## User workflow

1. Begin with a fresh CS2 process on a map and a living player, so earlier
   experimental cosmetic changes are absent from this baseline session.
2. Start `build/Release/GenesisLauncher.exe`, then the overlay.
3. Select the glove finish and press Apply once. Wait 10–30 seconds.
4. Send `build/Release/cs2overlay-gloves-debug.jsonl` and, if useful, the normal
   `build/Release/cs2overlay.log`. Both files can be read while the overlay runs.
   Describe whether animations are normal; report a visible glove change if one
   occurs. The diagnostic build itself does not attempt such a change.

The next overlay launch replaces the convenient latest JSONL file, but each
session also has a unique copy in `build/Release/logs/gloves-<session>.jsonl`.
Those archives are not overwritten or automatically deleted. Individual
sessions have a bounded byte budget, with a marker when recording stops.
Repeated Apply starts a new sampling window inside the same session.

## Recorded evidence

Each JSONL line is a separate JSON object, with schema, session, sequence,
UTC time and elapsed milliseconds. The file records:

- The diagnostic build marker, compiled date/time, execution mode and process
  binding. Snapshots include PID, process creation time where available, module
  identity, root pointers and selected settings.
- Pawn health/team, glove definition/IDs/quality/initialized state, refresh flag
  and paint/seed/wear current and historical initial values. Non-finite values
  retain validity and raw-bit information.
- The world-glove and first-person arms handles separately. Each is resolved
  through the native and SDK tables independently, with full handle/serial
  validation and RTTI-derived primary-vtable labels for known classes.
- Actor owner, scene node and model-name observations. An available actor with
  an unavailable model is different from an absent actor or failed entity read.
  Failed reads record stage, address, byte length and the immediate Win32 error.
  Root/identity changes invalidate dependent observations.
- Sampling windows, shared-controller errors and phases. A normal source build
  with diagnostics-only OFF additionally records dispatch requests, confirmed
  callback returns and item readback. A callback return or model-name read never
  becomes a claim that the pixels changed.
- Snapshot acquisition time in microseconds and target kernel/user CPU counters
  where available. These are measurements for the captured samples, not a
  claim about FPS or the cause of the reported animation slowdown.

The normal text log prints compact `GlovesDebug:` state changes. The JSONL file
contains the full data, including native/SDK table disagreement. Capture code
performs no memory writes or native game calls. No account IDs, authentication
data or unrelated process memory are collected.

## Reproduce the package and checks

Run from `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCS2OVERLAY_MUTATE_BINARY=OFF -DBUILD_TESTING=ON -DCS2OVERLAY_BUILD_TESTS=ON -DCS2OVERLAY_COSMETIC_DIAGNOSTICS_ONLY=ON
cmake --build build --config Release --target cs2overlay GenesisLauncher cs2overlay_glove_diagnostics_tests cs2overlay_glove_state_tests cs2overlay_skin_call_tests cs2overlay_skins_config_tests genesis_launcher_session_tests --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release -R '^cs2overlay.(glove_diagnostics|glove_state|skin_call|skins_config|launcher_session)$' --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
& .\build\Release\cs2overlay.exe --diagnostic-info
```

The diagnostic tests use synthetic memory. They exercise HUD/world association,
table disagreement, missing actors, failed model reads, stale identities,
unsupported profiles, non-finite attributes, flushed one-line JSON records,
concurrent writes and archive preservation across sessions. These checks do not
open CS2, invoke game functions, render previews or produce screenshots.

Live game acquisition is a separate check from the synthetic tests. It passed
for the user's 09:21 session: 30 read-only snapshots captured the first-person
actor/model, with native and SDK actor results agreeing. See the
[recorded baseline and limitations](glove-session-2026-12-12.md).
The standalone read-only `scripts/capture_glove_visuals.py` remains available
if the overlay cannot initialize; its command and provenance are recorded in
[the method guide](skin-methods.md#first-person-failure-after-the-visual-updater-repair).

Recorded local verification on 2026-12-12: Release x64 build and the five checks
in the command above passed. The installed binary's `--diagnostic-info` reported
`diagnostics_only: true`, `cosmetic_writes_allowed: false`, and
`screenshot_capture: false`. Build/test/install evidence is under
`build/glove-debug-setup/`. The subsequent live baseline does not test cosmetic
application or establish the cause of the animation slowdown; first-person
appearance remains unresolved. The UI/render preview
checks were not run for this diagnostic change.
