# Functional stability pass

Historical development-check record. A subsequent
[user-operated check on 2026-12-12](skins-main-thread-2000952.md#user-run-result-on-2026-12-12)
confirmed knife model replacement after the stock-token fix. The `not run`
entries below describe this earlier development pass; they do not erase that
later observation or extend it to other features.

## Delivery status

The implementation and local verification of the fixes below are **complete**.
The broader request to finish every feature to production quality is **partial**:
this session did not run or attach the overlay to CS2. Local tests do not establish
live aim behavior, entity associations, visual alignment, native cosmetic results,
HUD/model/animation acceptance or protection response.

Chams changes are **out of scope**. All six files in `src/features/chams/` match
their SHA-256 values recorded before this pass in
`build/chams-before-functional-pass.json`. The working directory already contained
edits, including a Chams pose edit; those existing edits were preserved.
No new process access method, native cosmetic binding, offset, concealment mechanism
or remote operation was introduced.

## Changes and evidence

| Area | Result and source | Local evidence |
| --- | --- | --- |
| Profiles | `src/config/config_manager.cpp` rejects non-object roots, wrong types, fractional/overflowing integers, oversized/nonfinite floats and malformed RGBA arrays before publishing settings or calling lifecycle hooks. Typed enum entries avoid accessing enum objects through `int*`. | `tests/config_validation_tests.cpp`; synthetic invalid profiles and real file save/load round trip. |
| Profile files/UI | Reject blank names, Windows reserved device names, traversal and repeated `.json` extensions. Enumerate regular profile files only. Use a wide executable path. Preserve selection by name when refreshing and select the newly saved profile. | Invalid names, directory exclusion and extension alias tested; selection behavior reviewed and built. |
| Input ownership | `src/input/input_manager.cpp` checks target focus/minimization immediately before mouse input, tracks ownership of a synthetic left press, releases it on focus loss/target changes/shutdown, retains ownership after failed release for later retry, and returns delivery success. | `tests/input_manager_tests.cpp` compiles the production implementation against fake Win32 functions; no real OS input is sent. |
| Key edges | Retain last observed key state when a consumer skips a polling frame; reject virtual key zero. | Held-key/skip/release/repress regression in the input manager test. |
| Frame/input lifecycle | `GameStateStore::Publish` stamps snapshots with monotonic time. The snapshot carries observed local-player life state. `src/features/input_activity.h` invalidates input state on inactive/dead/missing pawns, stale/future snapshots, respawn and update gaps over 250 ms. Aimbot and RCS consume each snapshot once. | `tests/input_feature_tests.cpp`, `tests/game_state_store_tests.cpp`; synthetic snapshots and fake input sink. |
| Aimbot | Reject negative bone indices and invalid movement arithmetic, reset lost-target state, and derive the FOV indicator from the current view-projection matrix instead of a fixed 106-degree constant. | Synthetic reachable movement, focus/death/stale gates, duplicate-snapshot suppression and known perspective projection/rotation cases. |
| Triggerbot | Reset the reaction delay on a target identity change, handle rejected mouse presses, and sample cooldown once per cooldown. | Synthetic target switch after elapsed delay; opening the menu and disabling release the generated press. |
| RCS | Explicit supported-weapon set; normalize weapon prefix/case. Establish a new baseline on weapon/shot-counter changes. Preserve fractional movement and reject nonfinite/overflowing arithmetic. | Synthetic small-step recoil sum, weapon/counter resets, unsupported weapons and extreme numeric input. |
| Radar | Expose custom scale and all four aspect choices; preserve the fourth choice in profiles. Fit stretched dots in the content rectangle and multiply edge opacity by configured opacity. Show a waiting state without a local pawn. | `tests/hud_behavior_tests.cpp` inspects actual ImGui vertices for all four aspect modes and checks dot alpha/clipping, including a small radar window. |
| Sound ESP | Age rings from event timestamps instead of the current render time; discard expired/future/malformed events, reset on clock rewind and clear rings on disable. | Actual headless ring geometry for fresh/expired events and cleared state after disable. Event timestamps use the same `now` time basis in `GameManager::UpdateCombatTelemetry`. |
| Crosshair/ESP | Hide the AWP overlay crosshair while dead; clear ESP combat visuals when disabled. Correct health-layout normalization to its two declared enum choices. | Headless AWP alive/dead/scoped cases; profile enum boundary check. ESP reset reviewed and built. |
| Bomb | Reject invalid timer values, retain unknown-site state, allocate height for defuse details and show whether defuse time fits the remaining bomb time. | Headless ImGui window dimensions, viewport placement and nonfinite-timer rejection. |
| Drawing | `src/render/draw/draw_list.cpp` checks for an active ImGui frame before accessing the background draw list, and rejects malformed geometry/colors. | Calls before context creation, before/after an active frame, malformed geometry and valid emitted vertices. |
| Bindings | Add all letter keys, navigation keys and numeric keypad keys; Backspace clears a binding and Escape cancels capture. | Static review and successful build. Interactive capture check is **not run**. |
| Build script | Remove the unsupported `GenesisLauncher.exe --self-test-scene-preview` call that entered the interactive launcher instead of running a test. | `cmd /c build.bat --no-pause` completed with exit code 0, including tests, installation and agent-asset checks. |

## Verification

Working directory for every command:
`C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

Observed configuration: Windows x64, C++20, Visual Studio 17 2022 generator,
Windows SDK 10.0.26100.0, Release, binary mutation OFF, bundled Dear ImGui and
nlohmann JSON 3.11.3 from the existing dependency cache.

1. Baseline: `ctest --test-dir build -C Release --output-on-failure --no-tests=error`
   — **passed**, 12/12 existing checks.
2. Before the profile fix:
   `ctest --test-dir build -C Release -R '^cs2overlay.config_validation$' --output-on-failure`
   — **failed**, `Accepted malformed profile: null`. This reproduced a pre-existing defect.
3. Configure:

   ```powershell
   cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCS2OVERLAY_MUTATE_BINARY=OFF -DBUILD_TESTING=ON -DCS2OVERLAY_BUILD_TESTS=ON
   ```

   — **passed**.
4. Build: `cmake --build build --config Release --parallel 1 -- /nodeReuse:false`
   — **passed**.
5. Full script: `cmd /c build.bat --no-pause` — **passed**, 16/16 CTest checks,
   installation under `build/Release`, required agent models present, exit code 0.
6. Final CTest: `ctest --test-dir build -C Release --output-on-failure --no-tests=error`
   — **passed**, 16/16 checks after the final numeric-boundary fixes.
7. Final installation:
   `cmake --install build --config Release --prefix build/Release` — **passed**.
8. Diff whitespace: `git diff --check` — **passed**. Git also reports existing
   LF-to-CRLF conversion notices; those are not test/build failures.
9. Chams preservation: compare `Get-FileHash -Algorithm SHA256` for the six recorded
   paths with `build/chams-before-functional-pass.json` — **passed**.

The added suites are `cs2overlay.config_validation`, `cs2overlay.input_manager`,
`cs2overlay.input_features` and `cs2overlay.hud_behavior`. Named CTest results are
saved in `build/Testing/Temporary/LastTest.log`.

The stability-pass installed `build/Release/cs2overlay.exe` matched the built executable
byte for byte. Its SHA-256 is
`503414EB92E997A93367A646677426B873FD8072D30E33C911F8918891BBBE24`.
This is the earlier artifact hash. The subsequent
[stock knife token fix](knife-subclass-tokens.md) records the replacement build.

## Remaining acceptance checks

| Stage | Status | Missing evidence / next check |
| --- | --- | --- |
| Static review, build and synthetic behavioral runs | **passed** | Bounded to the implementations and cases described above. |
| Local packaging / asset installation | **passed** | Executables and expected assets under `build/Release`. |
| Interactive menu, hotkey capture, DPI and GPU/device recovery | **not run** | Run `build/Release/GenesisLauncher.exe` in an authorized controlled session; exercise keyboard capture, window modes, resize and device recovery. |
| Live game attach and feature behavior | **not run** | Launch from the installed launcher and verify each feature in a controlled CS2 session, including death/respawn, Alt-Tab, minimization, process restart, different FPS/UPS and target changes. Crosshair index/handle interpretation and entity serial behavior remain live integration checks. |
| Native skin/model/material/HUD/animation acceptance | **not run** | Existing experimental integration and its build-specific profile were preserved; see `skins-main-thread-2000952.md` for the existing acceptance procedure. |
| Signing and scan | **not run** | Not performed by the requested source/build workflow. |
| Protection response | **not exercised** | No detector/enforcement observations were collected. |

To rebuild locally, run `cmd /c build.bat --no-pause` from the repository root.
For a user-operated session, open `build/Release/GenesisLauncher.exe`; Insert
toggles the menu and End exits the overlay. Keep `cs2overlay.exe` and the installed
assets beside the launcher. No production/server acceptance is claimed.
