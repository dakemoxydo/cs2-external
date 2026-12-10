# cs2overlay

Windows C++20 overlay project built with CMake, Visual Studio 2022 and Dear ImGui.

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

Run `build.bat` to configure the project, build Release, run the tests and
install the executable and assets in `build\Release`. Use
`build.bat --no-pause` for unattended builds.

For a clean build, keep the agent GLBs and `catalog.json` in
`assets/player_preview/`. The installer copies them to
`build/Release/assets/player_preview/` beside the executable.

Open `build\Release\GenesisLauncher.exe` to start or unload the overlay.
The Debug tab shows the exit status and the latest entries from
`cs2overlay.log`. Keep `cs2overlay.exe` next to the launcher. It also
supports direct launch.

The equivalent CMake commands are:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCS2OVERLAY_MUTATE_BINARY=OFF -DCS2OVERLAY_BUILD_TESTS=ON
cmake --build build --config Release --parallel 1
ctest --test-dir build -C Release --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
```

`build.bat` installs the linked executable directly. The launcher identifies
existing processes by the executable path and tracks its own processes
through a Windows Job Object.
Installable artifacts include the executables and models:

```powershell
cmake --install build --config Release --prefix dist
```

## Runtime assets and offsets

Chams loads skinned agent GLBs from `assets/player_preview/` beside the
installed executable. It matches the player's model resource to a GLB on
the same side, with Phoenix for T and SAS for CT as fallbacks. Offset JSON is
loaded from `cache_offsets/` and refreshed over HTTPS only after parsing and
validation succeed. A failed refresh keeps the last known-good offsets.

## Notes

This project interacts with a running game process and requires appropriate
authorization. Runtime integration requires an actual CS2 session and is not
covered by the unit tests; parser, configuration, and lifecycle code should be
tested independently first.
