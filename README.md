# cs2overlay

Windows C++20 overlay project built with CMake, Visual Studio 2022 and Dear ImGui.

Start with the [documentation index](docs/README.md),
[development and method reference](docs/DEVELOPMENT.md) and
[current handoff](docs/HANDOFF.md) for continuation work.
See [Structure.md](Structure.md) for subsystem ownership and
[Butterfly implementation notes](docs/butterfly.md) for source provenance,
feature limits, troubleshooting and verification records.

## Prerequisites

- Windows 10/11 x64
- Visual Studio 2022 with Desktop development with C++
- CMake 3.24 or newer
- Git with submodule support

Initialize dependencies from a clean checkout:

```powershell
git submodule update --init --recursive
```

## Build

Use the explicit CMake commands below for an unattended build, test and install.
All commands run from the repository root.

For a clean build, keep the agent GLBs and `catalog.json` in
`assets/player_preview/`. The installer copies them to
`build/Release/assets/player_preview/` beside the executable.

Open `build\Release\GenesisLauncher.exe` to start or unload the overlay.
The Debug tab shows the exit status and the latest entries from
`cs2overlay.log`. Keep `cs2overlay.exe` next to the launcher. It also
supports direct launch.

Build, test and install:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCS2OVERLAY_MUTATE_BINARY=OFF -DBUILD_TESTING=ON -DCS2OVERLAY_BUILD_TESTS=ON
cmake --build build --config Release --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
```

The `/nodeReuse:false` argument is for the Visual Studio/MSBuild generator used
above. `build.bat --no-pause` also configures, builds, tests, installs and checks
the required agent assets without opening the interactive launcher. The obsolete
`--self-test-scene-preview` launcher invocation has been removed.

The launcher identifies
existing processes by the executable path and tracks its own processes
through a Windows Job Object.
Installable artifacts include the executables and models:

```powershell
cmake --install build --config Release --prefix dist
```

## Runtime assets and offsets

Five bullet tracer styles and matching wall impacts are available under
**Visuals > Players > Shot Effects**, with an animated style preview. See
[bullet effects and verification](docs/bullet-effects.md).

Grenade throw previews, projectile markers, observed trails and approximate bounce
prediction are available under **World > Grenades**. See [grenade setup and limits](docs/grenades.md).

Chams loads skinned agent GLBs from `assets/player_preview/` beside the
installed executable. It matches the player's model resource to a GLB on
the same side, with Phoenix for T and SAS for CT as fallbacks. Offset JSON is
loaded from `cache_offsets/` and refreshed over HTTPS only after parsing and
validation succeed. A failed refresh keeps the last known-good offsets.

## Skins

`Skins` is a searchable inventory browser with offline item images, rarity and
weapon/team filters, favorites and an item-settings panel. Its imported snapshot
contains 2,309 entries: 1,456 weapon finishes, 696 knife variants across 20 knife
types, 63 agents and 94 glove finishes. Phase and Legacy variants are labeled.
See [the skin library guide](docs/skin-library.md) for coverage and verification.
The [cosmetic methods reference](docs/skin-methods.md) explains the native call
order, main-thread queue, model/material refresh, glove path and failure handling.

1. Launch `build/Release/GenesisLauncher.exe` and start the overlay.
2. Open `Skins`, choose a category, then search or filter the cards.
3. Select a card. For a finish, set wear, seed and optional StatTrak, then use
   `Apply finish`, `Apply gloves` or `Equip knife & finish`. Hold a gun during knife model changes.
4. For an agent, use `Use for Terrorists` or `Use for Counter-Terrorists`.
   Agent selections are independent for each team and apply while alive.
5. `Application & saved loadout` contains four mode switches and Retry.
   Save the loadout and favorites in `Settings > Profiles`.

All four update modes are off by default. The knife model path accepts the
default CT/T knife and all 20 catalog knife types, retaining Butterfly as the
default model for old profiles. An Original card clears the custom paint through
the native material update. Glove selections apply their type, paint, wear and
seed to the living player's embedded glove item and request the game's glove
refresh. See [glove evidence and limits](docs/glove-application.md). No separate
GLB preview asset is needed.
Stock recognition accepts both numeric and classname tokens. The reported
definition-59 token `609768950` is covered by the
[stock knife recognition fix and regression](docs/knife-subclass-tokens.md).

The external controller now queues its fixed cosmetic operation through
`SDL_RunOnMainThread(..., true)`. The knife path sets the model before invoking
the installed client's native `OnSubclassIDChanged` notification, which includes
HUD-model recreation logic. Inventory roots and full entity serials are checked
again inside the callback, and completion is polled without waiting on the UI.
On 2026-12-12, after the stock-token fix, the user confirmed that the knife
changed and worked in their session. The accompanying capture shows the normal
completion status, `Native subclass/HUD notification and model update returned
on the main thread. Check deploy and inspect.` This is informational; the last
sentence asks for an animation check and does not indicate a failed call.
See [the user-run result and its scope](docs/skins-main-thread-2000952.md#user-run-result-on-2026-12-12).
The feature remains experimental: separate HUD/animation cases, weapon finishes
and behavior across respawns, round changes and client updates still need their
own observations. Retry is for a paused/error state, not a completed update.
See [the current call profile and acceptance limits](docs/skins-main-thread-2000952.md).

The item panel configures paint-kit, wear, seed and StatTrak for 35 firearm
definitions and 20 knife definitions, including holstered owned items.
The callback writes fallback fields, calls the game's native attribute
setter and invokes its per-weapon material clear/regeneration sequence.
Attribute allocation stays with the game. No executable client patch or manually
published attribute buffer is used. Returned calls and attribute readback are
reported separately from visual acceptance.
`Settings > Profiles` saves/restores all finish, knife, agent, glove and favorite selections. Legacy profiles
without these settings do not inherit enabled writes. The independent switches
are `skinchanger_butterfly` for the model path and `skinchanger_enabled` for the
weapon finishes. `skinchanger_agents_enabled` activates the independent agent
model path; `skinchanger_gloves_enabled` activates glove application. Any of the
four can activate `Skins`. Agent model paths and team
assignments come from the validated catalog. Updates use the existing bounded
SDL queue and SetModel binding, with team/life checks and model-name readback.
New agent and additional knife/weapon paths require consuming-game validation;
the earlier user confirmation below concerned Butterfly. The native call profile
currently accepts only client PE timestamp `1796674819`, image size `43606016`
and matching cosmetic schema/bindings. Unsupported profiles pause explicitly;
the former active-only scalar path is retained as a tested utility, not selected
as a fallback by this native profile.

Disabling stops future changes. Existing changes persist until the game
recreates the item. A pending model call retains its code until completion;
closing the overlay during a pending call can retain one 8 KiB code/result
allocation in the game until game exit. Errors pause automatic work and expose Retry.
`Retry paused update` does not start a second call while another is unresolved.

Build output is `build/bin/Release/cs2overlay.exe`; installation copies it to
`build/Release/cs2overlay.exe`. Local tests use synthetic inventory data and
fake model objects in their own process. They do not attach to CS2.

The logger writes `cs2overlay.log` in the process working directory and
truncates it at initialization. Launcher-managed sessions use the executable
directory as their working directory. For direct launch from another folder,
look for the log in that folder.

## Last recorded verification

The latest recorded Release x64 build and all **24 CTest checks** passed
(15.53 seconds), including grenade-only rendering after map readiness,
hold/release retention, eye/aim geometry, bullet effects, native queue fixtures,
inventory, profiles, input and headless HUD behavior. The tested overlay EXE is
installed under `build/Release/`; its hash matches `build/bin/Release/`.
See [the current checkpoint](docs/HANDOFF.md) for exact commands, artifact identity
and outstanding live checks. No live grenade/tracer/aim acceptance is inferred
from this offline result. An earlier `build.bat --no-pause` run completed the full
build/test/install/assets path without launching the interactive application;
that historical result is separate from the latest build/test and EXE-copy checks.
See [the functional stability report](docs/functional-stability.md) for the
changes, exact verification commands and remaining runtime checks.
The current build is installed under `build/Release/`.
Static inspection of the user's installed client (`ClientVersion=2000952`)
found unique entries for all five current native bindings. The incompatible
archive patch is unused. Butterfly model replacement has a user-reported
successful session on 2026-12-12. Material, HUD-icon and individual animation
acceptance checks remain `not run`; the report did not enumerate those cases.
See [the current evidence record](docs/skins-main-thread-2000952.md);
[earlier inspection](docs/skins-2000952.md) describes the superseded source.

The read-only offline schema inspector is `scripts/inspect_skin_schema.py`
(Python 3.9+ and `pefile==2024.8.26`). Its report records DLL identity, field
record RVAs, missing/ambiguous classes and optional comparison to a dump. It
does not install offsets or load the DLL. Reproduction commands and the
partial extraction result are in that evidence record.
`scripts/inspect_cosmetic_calls.py` additionally checks the five call bindings,
native call sites, attribute-name strings and SDL exports without running CS2.

## Runtime integration

This project interacts with a running game process and requires appropriate
authorization. Runtime integration requires an actual CS2 session and is not
covered by the unit tests; parser, configuration, and lifecycle code should be
tested independently first.
