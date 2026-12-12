# Legacy firearm finish geometry

Recorded 2026-12-12. The user reported smeared weapon finishes, including AK-47
Asiimov and a winter-themed AK finish, then identified the symptom across Legacy
skins and requested a repair across weapons.

## Finding and delivered behavior

observed: `import_cosmetic_catalog.py` previously used the source `legacy_model`
flag only to append `[Legacy]` to a display name. The catalog/runtime application
did not retain that flag as structured data. `BuildWeaponPaintProgram` set native
attributes and regenerated materials without choosing the matching weapon body.
That is a confirmed implementation gap consistent with applying a legacy UV
finish to the current mesh. No pre-fix UV/frame capture was collected.

The source and active Release package now carry the metadata through to native
`SetBodygroup(entity, "body", choice)`: Legacy uses choice 1 and current/Original
uses choice 0. The world weapon is updated before material generation and again
after it. The associated first-person HUD weapon is resolved on the same guarded
SDL callback, with full handle/serial checks, and receives the same body choice.
Absent HUD handles are valid for holstered weapons; recycled identities are skipped.

The controller reads world/HUD mesh masks and no longer treats matching paint
attributes alone as a completed visual state. It compares the low two mesh bits
with the requested Legacy/current geometry, while native bodygroup handling owns
mesh updates and unrelated mask bits. It waits on unavailable/zero-resource
captures. A new HUD identity gets its own bounded application budget. Numeric
body choices are used only for the verified firearm `body` group; the existing
knife model/subclass path and glove callback were not replaced by this mechanism.

Delivery is complete at the source/build/package stages. In-game rendering of
this repair is **not run**; visible UV acceptance remains **partial** until a new
user-operated session. No CS2 process was running at the pre-install check.

## Metadata, scope and compatibility

The regenerated catalog contains 1,456 firearm entries: 899 Legacy and 557
current-model finishes. It covers the existing 35 firearms rather than special
casing AK-47. All 2,309 entries and their preview images remain available.
Knife metadata is retained but its model-specific application remains separate.

Catalog format is now version 2 with a required boolean `legacy_model`.
Missing/wrongly typed flags, conflicting geometry for the same definition/paint,
and old version-1 catalogs are rejected rather than silently selecting the wrong
mesh. Existing user profile fields are unchanged. Metadata is looked up by
definition/paint, not by parsing localized display names. An unknown painted
firearm finish reports missing metadata; a known firearm's explicit Original
reset chooses current geometry.

observed: every firearm flag matched the retained installed `items_game` text
extraction, with zero mismatches. Example anchors in
`build/glove-visual-analysis/items_game.flat.txt`:

| Paint | Native name | Evidence line | `use_legacy_model` |
| --- | --- | --- | --- |
| 801 | `cu_ak47_asiimov` | 122510 / 122511 | 1 |
| 490 | `cu_ak47_winter_sport` | 119967 / 119968 | 1 |

Paint 490 is catalogued as Frontside Misty. The user's winter-themed wording
was not independently mapped through a localized item definition; this example
does not guess which localized string their UI used. The fix is general.

The comparison uses the retained extraction, not a new game/VPK mutation.
Its SHA-256 is `63BB8FB29A58C8F95439F56BFCE60864C9B5BBDAA50AD92AAE00B8E4E45FF251`.
The full comparison, catalog hash and counts are in
`build/weapon-geometry-fix/catalog-vpk-comparison.json`.

Research leads: [WeaponPaints bodygroup selection](https://github.com/Nereziel/cs2-WeaponPaints/blob/main/WeaponAction.cs)
and the retained [DemoTools2 implementation](https://github.com/janglijoshi/DemoTools2/blob/38c199942d7e3745a29aa589e536faaf51c30461/src/skins.cpp).
Their mechanisms were checked against this exact client; no downloaded binary
was loaded and no network/server feature was added.

## Exact-client native evidence

Client SHA-256: `1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373`;
PE timestamp `1796674819`, image size `43606016`, previously identified version
`2000952`. Addresses below are client RVAs, not live addresses.

| Value | Kind / provenance |
| --- | --- |
| `0x963570` | Native Win64 `void(entity*, const char*, int)`; model lookup at `0x963588`, named-group lookup at `0x963598`, commit call at `0x9635A9` |
| Weapon + `0x1990` | Private full HUD-weapon handle; reads at `0x81FF25` and `0x82001E` in the native subclass/HUD path |
| `m_pGameSceneNode = 0x330` | `C_BaseEntity` schema; verified and required by the runtime visual profile |
| `m_modelState = 0x140` | `CSkeletonInstance` schema; verified and required by the runtime visual profile |
| `m_MeshGroupMask = 0x208` | `CModelState` schema record RVA `0x21F91E0`; readback only |

`scripts/inspect_weapon_geometry.py` gates on the exact file hash and decodes
native instructions from exception-directory entries. It records schema values,
the two HUD-handle reads and the setter's native calls. Its corrected logical
function windows include the complete final RET/tail-JMP instructions.
`inspect_cosmetic_calls.py` verifies nine unique executable/unwind-entry
signatures, including the new setter, and its native call sites. Neither script
loads a DLL or opens a process. Runtime binding discovery retains the existing
PE/schema/signature checks; changed builds require fresh reconstruction.

## Verification

| Named check | Status | Evidence |
| --- | --- | --- |
| Static native layout/binding checks | passed | `native-layout.json`, `cosmetic-calls.json` |
| Changed-client rejection | passed | Synthetic modified file rejected before private layout decoding |
| Firearm metadata comparison | passed | 1,456 entries; zero differences from the retained native extraction |
| Release x64 build | passed | Overlay, native-call/catalog and both UI preview targets |
| Relevant CTest suite | passed | 7/7; `weapon-geometry-fix/ctest.xml` |
| Additional geometry/catalog regressions | passed | 2/2 after adding all-definition Legacy/Original transitions and malformed metadata cases; `geometry-regressions.xml` |
| Browser/menu interactions | passed | Both production UI fixtures executed with `--no-captures`; no target access |
| Packaging | passed | Built/installed EXE and source/installed catalog hashes match; active mode confirmed |
| Runtime observation: new bodygroup/UV rendering in CS2 | not run | Requires a new user-operated session |
| Protection response | not exercised | No protection assessment |

The native-call fixtures execute generated code with local stand-ins. They cover
world/HUD Legacy/current transitions, Original reset, retaining unrelated mesh
bits, absent HUD sentinels, recycled serials, stale queue guards and wrong-thread
rejection. Readback tests distinguish mismatched HUD geometry, failed reads,
missing schema and captured state. Catalog tests include Asiimov/Frontside Misty,
every imported firearm, unknown finishes, invalid flags/version and conflicts.
These are not a claim that the real shader/UV output has been observed.

Working directory: `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

```powershell
python scripts/import_cosmetic_catalog.py --images 0
python scripts/inspect_weapon_geometry.py --client 'F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive/game/csgo/bin/win64/client.dll' --output build/weapon-geometry-fix/native-layout.json
python scripts/inspect_cosmetic_calls.py --game 'F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive' --output build/weapon-geometry-fix/cosmetic-calls.json
cmake --build build --config Release --target cs2overlay cs2overlay_skin_call_tests cs2overlay_cosmetic_catalog_tests cs2overlay_skin_browser_preview cs2overlay_menu_preview --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release -R '^cs2overlay\.(skin_call|glove_state|glove_diagnostics|skins_config|cosmetic_catalog|skin_patch|weapon_inventory)$' --output-on-failure --no-tests=error --output-junit weapon-geometry-fix/ctest.xml
& .\build\tests\Release\cs2overlay_skin_browser_preview.exe build/weapon-geometry-fix/browser --no-captures
& .\build\tests\Release\cs2overlay_menu_preview.exe build/weapon-geometry-fix/menu --no-captures
cmake --install build --config Release --prefix build/Release
```

The existing CMake cache retains diagnostics-only OFF and binary mutation OFF.
The importer used populated source metadata; no preview download was requested.

Installed EXE SHA-256:
`4B20762A82F52D53F461948ECF3DC884339B8017C6962E5B79B99E89E71BD478`.
Installed version-2 catalog SHA-256:
`738A94F31C07F04C57A714C7CE2BB2595882B73F2F8F5B20D164E3A2896F8388`.
`build/weapon-geometry-fix/artifacts.json` records both matching pairs and mode.

## User check and rollback

Launch `build/Release/GenesisLauncher.exe`, select AK-47 Asiimov and Apply once.
Compare its first-person placement, then change to a current-model finish and
back to Legacy. The same selection path applies across firearms. `Paint:` log
lines retain definition, paint, requested Legacy flag, pre-call world/HUD masks
and attempt number. Item readback alone remains separate from visible acceptance.

Rollback requires the matching old executable **and catalog**. With the overlay
closed, restore:

```powershell
Copy-Item -LiteralPath 'build/weapon-geometry-fix/before/cs2overlay.exe' -Destination 'build/Release/cs2overlay.exe'
Copy-Item -LiteralPath 'build/weapon-geometry-fix/before/catalog.json' -Destination 'build/Release/assets/cosmetics/catalog.json'
```

The backup EXE is the prior preview-restored build, SHA-256
`7A47A2CB9ED23EB30D4D688E08F9E0EFEC84B2E67F937EB5FAF8F55A96DC8C4D`;
its version-1 catalog SHA-256 is
`F2A781A61800536D0CA9CF2E537E1CC34048A81433F759EEEDC7A96EC904FCBF`.
Older glove/preview backup executables also require that version-1 catalog.
Restoring files does not restore already changed game objects; a fresh game
process provides a clean baseline when investigating a regression.
