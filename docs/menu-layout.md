# Overlay menu and player preview

Updated 2026-12-12. The interface remains native Dear ImGui / Direct3D 11.

## Layout and interactions

The menu retains the original Genesis theme colors, background treatment,
highlighted borders and rounded panels, with the newer navigation and toggle
layout. The background is opaque to the game. Theme choices continue to use the
shared appearance preference.

## Typography rules

Use the original **CyGrotesk Grand Dark** for the Genesis wordmark, page and card
headings, popup/group headings, sidebar section names and page/category tabs.
Use **Ubuntu Regular** for setting labels, values, editable text, ordinary action
buttons, descriptions, status messages, key hints, tooltips and HUD text. Do not
apply the heading font to an entire page or infer font roles from atlas order.

The roles are owned by `Genesis::LoadInterfaceFonts` in `src/ui/glass.cpp`.
`ImGuiManager::GetHeadingFont()` supplies headings;
`ImGuiManager::GetMenuFont()` supplies body text. The overlay's default font is
Ubuntu. The launcher also uses Ubuntu for body copy while retaining its original
heading face. New controls must select their role explicitly and balance font
push/pop calls.

Bundle the files in `fonts/` beside each executable. Development lookup also
checks nearby `assets/fonts/` directories. Missing Ubuntu falls back to Segoe UI,
then ImGui's default; missing CyGrotesk falls back to the body font so text remains
visible. Those are recovery paths, not acceptable substitutes in the font check.
CMake copies the font directory after building and installs it with both
executables. Keep the existing local `CyGroteskGrand-Dark.otf` asset available.

Ubuntu is supplied from the [Google Fonts Ubuntu directory](https://github.com/google/fonts/tree/main/ufl/ubuntu).
The bundled `assets/fonts/UFL.txt` and `COPYRIGHT.txt` accompany the unmodified
font. Observed on 2026-12-12: `Ubuntu-Regular.ttf` SHA-256 is
`3128df86a31805618436d0ae5651ba4285d0c9de0a39057d025f64ee33bceb64`.

## Settings layout

Visuals has ESP, Chams, Radar and Other tabs. ESP has a box mode and a health
mode, a single label palette, and a card for lines and arrows. Model options
in the preview hold the agent selector and motion. Chams keeps material,
colors and effects on its own page and shows settings relevant to the selected
material, palette and effects. Radar keeps Rotate Map, Zoom, Point Size and
Show Teammates inline. Color Mode chooses which swatches are relevant. The
option next to Enable Radar contains background opacity and calibration.

Other has Shot effects, Grenades and HUD & alerts foldouts with switches
available when closed. The four grenade controls are Enable Grenades, Before
Throw, After Throw and Details. Sound Ring Size scales the three event radii
together and Display Time controls the total expansion and fade duration.
The workspace and preview column keep the same bounds
when switching Visuals tabs. Each tab keeps its own settings scroll position.

Controls with a few extra parameters use a three-dot button next to the switch.
The button opens the corresponding settings without changing the switch.
Escape dismisses an active popup or cancels a key binding, and Insert closes
the menu directly. The selected sidebar item uses a highlighted fill and border.

Combat keeps activation controls on the page, groups secondary conditions and
uses one delay range. Shared Input edits the sensitivity used by Aimbot and
Recoil. Grenade physics, tracer calibration, data sources and debug options
are in Settings > System > Diagnostics. The sidebar provides theme selection.
Profiles refreshes on entry and after a save, with manual refresh in the list menu.

Skins keeps separate filters for Guns, Knives, Gloves and Agents and labels the
Filters button with its active count. The catalog and item settings scroll
separately. Wear is available in the item panel. Pattern seed and StatTrak are
in Advanced Finish for supported items. Agents lists both team slots with
independent clear actions. Apply and status remain pinned to the item footer,
which wraps status messages and exposes Retry when the cosmetic controller reports a pause. Loadout holds
the application switches.

Profiles retain their existing fields. Opening a page does not replace saved
values. An unmatched grenade or Chams combination is displayed as Custom.
Recoil displays Separate Axes when the two saved strengths differ. Choosing a
combined control changes its underlying fields explicitly. Appearance settings
that are no longer shown still use their stored values when loading a profile.

The default window is 1260 x 760 logical pixels, constrained to the display.
The player preview pane is 320 logical pixels wide (previously 224), with more
space for the agent and a larger portrait render target. The preview is shown
beside settings when a 320-pixel pane, the panel gap and at least 420 logical
pixels for settings fit. Settings columns stack when necessary. At smaller sizes,
Show preview / Back to settings switches the content area. Resizing the display
also constrains the existing window size and position. Profiles are accessible
from the caption; the saved list scrolls independently.

## Preview rendering

`src/render/model_preview.cpp` loads GLB skin joint indices, normalized byte or
short weights (or float weights), inverse bind matrices and node hierarchy.
It rejects invalid counts, joint indices, zero/invalid weights, nonfinite
transforms, excessive joint counts and invalid traversal. A 256-matrix constant
buffer drives vertex skinning. The projection is fitted to the posed geometry.
Skeleton lines in the player preview use the same cached pose and camera.
The 420 x 780 portrait target and 2.2 maximum model scale support the wider pane;
viewport margins still constrain the model so labels and feet remain visible.

The local agent assets have skeletons but no animation clips. Still, Idle and
Look around use an authored relaxed stance and procedural breathing/head motion;
they do not reproduce the original CS2 menu animation. Animated texture updates
are capped at 30 Hz; static previews reuse the cached texture. Agent selection,
enemy/team selection, drag rotation and double-click orbit reset remain local.
Exact game-menu animation requires an appropriate exported/licensed animation
clip and clip playback support. Other game-facing rendering is unchanged.

## Restored ESP and Chams preview visibility

observed on 2026-12-12: the installed `imgui.ini` retained a menu size of
1180 x 728. The newer `content >= Px(976)` layout condition treated that saved
window as compact and hid the complete side pane. ESP and Chams preview
implementations were still connected; the regression was their visibility.

`Menu::Render` now requires room for the existing 320-pixel pane, panel gap and
a 420-pixel settings workspace. `UI::SettingsColumns` handles stacking cards
when two settings columns do not fit. Both ESP and Chams use the restored side
pane; narrow displays retain Show preview / Back to settings. The saved menu
position/size was preserved rather than resetting `imgui.ini`.

A regression case in `tests/menu_preview.cpp` sets 1180 x 728, checks the pane
on ESP, switches to Chams, checks it again and restores the original fixture
size. Before the fix it failed with `Missing menu window: /PreviewPane`. After
the fix the entire offline menu check passed, including 1280 x 900 and 800 x 600
behavior. `--no-captures` disables file captures while exercising rendering and
interactions. Chams' external rendering boundary remains a test double; this
check establishes pane visibility/routing, not a live material image.

Build and packaging passed with cosmetics diagnostics-only OFF. Evidence is in
`build/preview-restore/artifacts.json` and `install.log`. Built/installed overlay
SHA-256: `7A47A2CB9ED23EB30D4D688E08F9E0EFEC84B2E67F937EB5FAF8F55A96DC8C4D`.
The user-confirmed glove build was preserved as
`build/preview-restore/cs2overlay-gloves-confirmed-before.exe`, SHA-256
`A5EC7D5C04A46645D173820D90E7B8CA1E47D923D80EBC6D6BD6849E10B33645`.
The glove implementation was not edited for this UI change. New live menu
observation is not run.

Commands from the repository root:

```powershell
cmake --build build --config Release --target cs2overlay cs2overlay_menu_preview --parallel 1 -- /nodeReuse:false
& .\build\tests\Release\cs2overlay_menu_preview.exe build/preview-restore-check --no-captures
cmake --install build --config Release --prefix build/Release
```

## Verification and reproduction

Run from the repository root in an environment that can execute MSVC and the
installed Python interpreter:

```powershell
cmake -S . -B build -DFETCHCONTENT_FULLY_DISCONNECTED=ON `
  -DCS2OVERLAY_MUTATE_BINARY=OFF -DBUILD_TESTING=ON -DCS2OVERLAY_BUILD_TESTS=ON
cmake --build build --config Release -j 4
ctest --test-dir build -C Release --output-on-failure --no-tests=error
build/tests/Release/cs2overlay_menu_preview.exe build/menu-preview
cmake --install build --config Release --prefix build/Release
```

`FETCHCONTENT_FULLY_DISCONNECTED` assumes dependencies are already populated.
Omit it on a clean checkout with network access. The UI preview links production
menu pages, model rendering and configuration code to explicit game/network
boundary doubles. It cannot attach to CS2 or instantiate game features.

Observed: Release build and the 26-test CTest suite passed. The menu check renders
actual DX11/WARP images at 1280 x 900 and 800 x 600, 100% scale. It exercises
switch binding, independent options, Escape routing, navigation,
profile shortcut, compact preview, display fitting and the close request. Model
checks cover Phoenix/SAS rendering, changing idle frames, stable Still frames
and rejection of a synthetic zero-weight GLB. Existing config tests exercise
save/load round trips. The skin-browser check retains its state assertions and
uses click coordinates updated from the new actual captures.
The menu check requires the actual Ubuntu and CyGrotesk font sources and checks
the 320-pixel preview width; it does not accept a fallback font silently.
After the style/font restoration and preview enlargement, the Release overlay,
launcher and both UI preview targets built successfully. The five affected
checks (`appearance`, `skins_config`, `config_validation`, `skin_browser`,
`menu_layout`) passed again. This is separate from the earlier 26-test milestone.
`menu_layout` compares workspace, settings and preview bounds across ESP,
Chams, Radar and Other. It exercises the inline Radar controls, the three Other
foldouts, the six quick switches, the grenade modes and shared sound controls.
It checks access to the Combat and System panels and preservation of independent
Recoil strengths. `skin_browser` exercises Filters, all four Apply paths,
the paused Retry action, and Apply in a 440 x 460 viewport without scrolling.
`config_validation` checks profile round trips for legacy grenade combinations
and independent Chams and Recoil options.

Captures are in `build/menu-preview/`, including `players-wide.png`,
`chams-wide.png`, `radar-wide.png`, `other-compact.png`, `other-hud-wide.png` and
`preview-compact.png`. The catalog,
filters and compact item panel are captured in `build/skin-browser-preview/`.
UI capture colors follow the current shared theme.

Live game observation and high-DPI visual comparison are not run. The offline
Chams integration boundary returns no game-facing material preview, so these
captures establish UI layout and local agent preview behavior only. Launch
`build/Release/GenesisLauncher.exe`, open the overlay with Insert, then compare
the live menu at the target desktop DPI to verify that remaining stage.
