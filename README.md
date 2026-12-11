# cs2overlay

Windows C++20 overlay built with CMake, MSVC and pinned Dear ImGui.
[Documentation](docs/README.md) contains the method guides and current check
results; [Structure.md](Structure.md) is the directory map.

## Build and install

Prerequisites: Windows 10/11 x64, Visual Studio 2022 Desktop development with
C++, CMake 3.24+, Git and Python 3.10+ for the offline tests/tools.

```powershell
git submodule update --init --recursive
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCS2OVERLAY_MUTATE_BINARY=OFF -DBUILD_TESTING=ON -DCS2OVERLAY_BUILD_TESTS=ON
cmake --build build --config Release --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
```

`build.bat --no-pause` also builds/tests/installs and checks required agent
assets. Its MSBuild `/nodeReuse:false` setting belongs to the Visual Studio
configuration above. Compiled EXEs are under `build/bin/Release`; the normal
installed launch directory remains `build/Release`. Keep launcher and overlay
together. Installation preserves profiles and offset caches. A separate export
can use `--prefix dist`.

## Resources

The cosmetic catalog, 2,309 PNGs and notices are tracked in `assets/cosmetics`.
Maps and skinned agent GLBs are local packs, excluded from Git. Put agent GLBs
and their catalog in `assets/player_preview/`, maps in `assets/maps/`; install
copies them beside the application. Chams and player previews use the agent
pack; occlusion, grenade prediction and bullet surfaces use maps. Missing map
geometry does not silently become collision-free prediction.

The default test suite creates its own tiny physics map and needs no installed
game or local game-derived resource pack. [Asset maintenance](docs/assets.md)
documents map packing, exact geometry comparison and cleanup. The optional
older three-weapon artistic preview uses `assets/skin_preview/` and is retained
through `--self-test-skins`.

## Use

Start `build/Release/GenesisLauncher.exe`, then start the overlay. Direct launch
is supported. Insert opens the menu; End exits. Launcher Debug shows process
status and recent log entries. Profiles live in `configs/` beside the executable;
offsets load from `cache_offsets/` and refresh only after validation.

- **Visuals:** players/Chams and Shot Effects. Five tracer styles and wall FX
  support saved muzzle calibration; exact animated muzzle attachment is not
  implemented. See [bullet effects](docs/bullet-effects.md).
- **World > Grenades:** independent held/released prediction and observed
  projectile trails; map readiness is required. See [grenades](docs/grenades.md).
- **Skins:** search/filter cards, select an item and Apply; set wear/seed and
  StatTrak where offered. Hold a gun while changing a knife model. Agent choices
  are independent for T/CT; agents/gloves wait for a living pawn. Save loadouts
  and favorites in Settings > Profiles.

[Cosmetic methods](docs/skin-methods.md) cover 35 firearm definitions, 20 knife
models, 63 agents and 94 glove finishes across eight types. Four cosmetic modes
are independent and off by default. Original requests a native paint reset;
disabling stops future changes. Native updates use one bounded SDL main-thread
queue with identity checks and completion readback. Retry handles paused work,
not an informational completed status.

The current native profile accepts only its inspected client identity/schema;
unsupported builds pause. [Exact-client evidence](docs/skins-main-thread-2000952.md)
records the native bindings and the user-confirmed Butterfly replacement.
Returned calls/readback are separate from visual acceptance. New item cases,
HUD/animation/lifecycle outcomes and live grenade/tracer/aim alignment need
consuming-game observations; no cross-build or protection claim follows from
an offline test pass. [Current status](docs/HANDOFF.md) keeps those stages separate.
