# Skin library

Implemented on 2026-12-12. This extension replaces the earlier Butterfly-only
and three-weapon form with an image browser and a shared cosmetic loadout.
It preserves the previously recorded Butterfly result; that user observation
does not validate the newly added agent, knife or weapon cases.

For the complete call sequences, source methods, persistence keys, previous
failure causes and recovery rules, see [Cosmetic application methods](skin-methods.md).

## Interface

The design follows the existing menu theme rather than introducing a second
theme. The active theme supplies the panel/accent colors; item rarity colors
retain the source values (`#4b69ff`, `#8847ff`, `#d32ce6`, `#eb4b4b`, etc.).
Readable existing HUD typography is used for item names and controls. The
layout is a left-aligned image grid with a dedicated selection/settings column;
in narrow windows, the settings panel follows the grid vertically. The item
image, finish/agent name and rarity stripe provide the hierarchy. There is no
automatic background animation or artificial rarity effect.

Four categories are available: Weapons, Knives, Agents and Gloves. Controls
include free-text search across names/collections, weapon or team filters,
rarity filters, name/rarity sorting, favorites, wear, seed and StatTrak where the
source says it is available. Source phase names and Legacy labels distinguish
otherwise identical finish names. Agent cards show the character name first
and the organization second.

Selecting a card edits a draft; Apply commits it. Per-weapon enable, team-agent
clear actions and the four mode switches remain separate. Loadouts and
favorites are saved through the existing Settings > Profiles flow.

The existing theme can be changed through Settings; no Chams implementation
was edited for this UI. Concurrent workspace changes were preserved.

## Data and assets

observed: the imported [ByMykel/CSGO-API](https://github.com/ByMykel/CSGO-API)
snapshot contains 2,246 skins and 63 agents. `assets/cosmetics/catalog.json`
records both raw-source SHA-256 values and the import timestamp. Inventory
images come from the per-item Steam economy URLs supplied by that metadata.
The running overlay performs no downloads.

| Category | Imported entries | Application |
| --- | ---: | --- |
| Weapons | 1,456 | 35 firearm definitions, through the existing native paint/material path |
| Knives | 696 | 20 model definitions, including Original cards and phase variants; model plus optional finish |
| Agents | 63 | Independent T/CT model selections; main-thread SetModel and model-name readback |
| Gloves | 94 | Eight glove definitions; native item attributes and the game's glove refresh flag |

All 2,309 images were downloaded successfully as local PNGs (134.32 MiB).
Presence, PNG signatures and bounded dimensions were checked for every entry.
The source metadata license and image ownership notice are installed beside
the catalog. Fullness is relative to this imported snapshot, not an assurance
that future CS2 items or every possible wear/pattern outcome are enumerated.

Reproduce the import from the cached raw inputs:

```powershell
python scripts/import_cosmetic_catalog.py --images -1
```

For fresh raw metadata, use a new `--source` directory or remove only the two
known raw JSON files in `build/catalog-source` before importing. No game files
are replaced. The generated `cosmetic_definitions.h` retains the first three
configuration slots for legacy AK-47/M4A1-S/Glock profiles.

## Implementation and limits

- `cosmetic_catalog.cpp/.h` validates the local catalog, IDs, numeric fields,
  rarity colors, wear ranges and team/model paths before publication.
- `cosmetic_images.cpp/.h` decodes local WIC images and keeps at most 96 GPU
  entries. At most three new images are decoded in one frame. Images already
  referenced by the current frame cannot be evicted; shutdown/device recovery
  clears textures before renderer teardown. Missing images have an explicit state.
- `tab_skins.cpp` owns browser state and commits selections through the existing
  settings facade. Only visible grid rows are submitted using ImGuiListClipper.
- Knife targets use the existing guarded model/subclass operation, parameterized
  by the 20 known definition IDs. Numeric tokens use the already established
  MurmurHash2 convention; Butterfly retains its original destination token.
- Agent updates use the existing verified SetModel binding and SDL scheduler.
  The callback rechecks owned inventory/pawn identity, team and life state;
  completion additionally reads the model name through the existing scene-node
  schema. The embedded model path must be a validated `agents/models/*.vmdl`
  catalog path. This is a fixed cosmetic operation, not a generic call interface.
- Glove updates use the native attribute setter on the pawn's embedded item,
  then set the inspected glove-refresh flag. They do not address weapon fallback
  fields or call weapon material regeneration on a pawn. See the
  [glove application evidence](glove-application.md).
- One queue serves knife, finish, agent and glove operations. A pending operation keeps
  its own selected target and resources alive. Attempts remain bounded to three;
  failures pause and expose Retry. The exact existing client profile is retained.

Original cards apply paint zero through the native attribute/material operation
to clear an existing custom finish. Disabling a mode or
clearing a team choice stops future operations; current appearance can last
until the game recreates the item/player. First-person sleeves, animations,
resource readiness, death/respawn, rounds and all new target types need separate
live checks. No new live CS2 run was performed for this extension.

## Verification

All commands ran from `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

```powershell
cmake --build build --config Release --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
```

The earlier UI extension passed 21/21 checks. The current build and full-suite
results, executable hashes and installed catalog count are recorded in
`build/skin-library-artifacts.json`; this includes the new glove-state check.
`cosmetic_catalog` covers the actual imported catalog, every supported
definition, team lookups, malformed input and a locally executed agent ABI
fixture. `knife_model` executes the guarded operation against fake objects for
all 20 target types. Profile tests round-trip every finish slot, knife type,
both agent selections, glove type/paint/wear/seed and favorites, while retaining
legacy profile behavior. The native paint callback fixture executes paint and
Original reset for all 55 weapon/knife definitions. The glove callback fixture
executes all eight types and rejects stale pawn/team/life/serial/item state,
queue rejection and wrong-thread execution before mutation.

`skin_browser` renders the actual browser and local images with a WARP D3D11
device. It clicks the actual favorite, weapon Apply, knife Apply and agent-team
Apply controls, plus glove Apply, and verifies committed settings. It captures four categories
and a narrow layout under `build/skin-browser-preview/`. Those images establish
an offline UI render, not live game behavior. A temporary link failure left the
knife test executable absent during one run; relinking succeeded and the
subsequent full suite passed. No cause was attributed to that file-access error.

Final build and packaging — **passed**. The earlier UI extension needed approved
expanded execution permissions to update existing copied files. The glove
revision's install completed in the restricted shell without a new escalation.
No ACL, security setting or running game process was changed. The installed executables match their build outputs,
and all 2,309 installed image hashes match the source images. Artifact hashes
and the final check result are recorded in `build/skin-library-artifacts.json`;
installation output is in `build/skin-library-install.log`.

The glove revision's full suite passed **23/23 checks**, including a concurrently
added local-geometry check. An initial build exposed a duplicate variable name
in the new Original-reset test, which was corrected. A later preview link
reported LNK1104 for `config_manager.obj`; that object existed on inspection,
and the unchanged final build succeeded. Its cause remains unknown. The final
build log and CTest XML/log are retained alongside the artifact report.

The installed overlay SHA-256 is recorded alongside its build-output hash in
`build/skin-library-artifacts.json` after installation.

One unrelated build blocker in concurrently added grenade source was corrected:
the local variable `near` conflicted with the Windows macro and was renamed
`nearPlane`, without changing its value or logic.

Requested UI/catalog/loadout implementation: **complete** for the listed weapon,
knife, agent and glove paths. New consuming-game
acceptance: **not run**. Use `build/Release/GenesisLauncher.exe` for the installed
application and exercise new item/model choices in a controlled user session.
