# Glove application: client 2000952

Implemented on 2026-12-12. Source application is connected for all 94 imported
glove finishes across eight definitions: 4725, 5027, 5030, 5031, 5032, 5033,
5034 and 5035. This extends the [skin library](skin-library.md).
The [shared methods reference](skin-methods.md) connects this glove path to
selection, persistence, the SDL queue, other cosmetic modes and failure handling.

## Evidence

observed: read-only inspection of
`F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive/game/csgo/bin/win64/client.dll`
found SHA-256 `1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373`,
PE timestamp 1796674819 and image size 43606016 bytes. The schema records below
are unique static records, not guessed constants from a different client.
Field offsets are bytes relative to the named object; record locations are
client image RVAs. `build/glove-field-inspection.json` contains the full report.

| Symbol | Object-relative offset | Field record RVA |
| --- | ---: | ---: |
| C_CSPlayerPawn::m_EconGloves | 0x17A0 | 0x2234000 |
| C_CSPlayerPawn::m_bNeedToReApplyGloves | 0x179D | 0x2233FE0 |
| C_EconItemView::m_iItemDefinitionIndex | 0x1BA | 0x2250D00 |
| C_EconItemView::m_iEntityQuality | 0x1BC | 0x2250D20 |
| C_EconItemView::m_iItemIDHigh | 0x1D0 | 0x2250D80 |
| C_EconItemView::m_iItemIDLow | 0x1D4 | 0x2250DA0 |
| C_EconItemView::m_bInitialized | 0x1E8 | 0x2250E00 |

observed: disassembly from PE unwind function boundaries finds a write of one
to the refresh flag at RVA 0x7988B0 following an embedded-item copy, a flag check
at 0xC60987 and a clearing write at 0xC60A39. The read-only inspector records
12 instruction references with surrounding instructions. These observations
establish that this client consumes the flag; they do not establish that a
particular selected resource was rendered.

derived: the glove item is embedded at pawn + 0x17A0. Applying C_EconEntity
weapon fallback offsets to this address would target unrelated pawn storage.
The new path therefore uses the established native item attribute setter and
glove flag, with no weapon material-regeneration call on the glove item.

The local reference implementation at
`build/reference/native-attributes/cs2skinchangermenu/skin_changer/gloves.cpp`
(revision `1acbef8f711818326a402ca25142534cbf89017e`) supplies a matching embedded
item/native setter/initialized/reapply sequence. Its separate viewmodel-event
invalidation was not imported: that event layout and magic value have no
matching current-client validation. The historical external reference's
arbitrary account ID and fallback-field writes are not part of this path.

Reproduce the static report from the workspace:

```powershell
python scripts/inspect_glove_fields.py --client 'F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive/game/csgo/bin/win64/client.dll' --output build/glove-field-inspection.json
```

The script requires pefile 2024.8.26 and capstone 5.0.7. It reads the DLL as data
and refuses a different profile in its static-check result. A game update
requires fresh schema, native binding and instruction-reference validation.

## Connected operation

Selecting a glove card edits a draft. `Apply gloves` commits definition, paint,
wear and seed, enables glove updates and clears a previous pause through the
existing Retry path. StatTrak is always disabled for gloves. The profile stores
`skinchanger_gloves_enabled`, `skinchanger_glove_definition`,
`skinchanger_glove_paint`, `skinchanger_glove_seed` and `skinchanger_glove_wear`.
Legacy profiles keep glove writes disabled.

The controller waits for a living T/CT pawn and owned inventory. Its one
existing SDL queue rechecks pawn, inventory roots, full entity serial and the
anchor's definition inside the callback. The glove operation additionally
rechecks life, team and captured glove definition/initialization before writes.
It sets initialized false, the chosen definition, high/low item IDs to -1 and
quality to 3; calls the native setter for paint, seed and wear; sets initialized
true and requests the game's glove refresh. Attribute allocation remains owned
by the game. It does not create a wearable entity or overwrite an account ID.

Completion confirms the selected definition, initialized state, IDs, quality
and native attributes 6/7/8 by readback. The refresh flag may already have been
consumed, so either zero or one is accepted. A matching state is left alone.
A pawn/selection change resets the attempt budget. Calls are spaced by 250 ms
and limited to three attempts for the selected pawn/configuration. An error
pauses the shared queue and exposes Retry. Pending code/data remain alive until
the scheduler and callback both confirm completion.

## Verification and limits

synthetic: the local x64 callback fixture executes all eight glove definitions
with native-call stand-ins. It checks Win64 argument placement, call order,
main-thread dispatch and no writes to weapon fallback locations; invalid
life/team/pawn/full serial/definition/initialized state is rejected before
mutation. The separate readback fixture covers missing schema, overlapping
fields, failed reads, empty/invalid attribute vectors, duplicate attributes and
the consumed-refresh case. Profile save/load and the actual WARP-rendered glove
Apply button are exercised separately.

| Stage | Status | Evidence |
| --- | --- | --- |
| Static review | passed | Exact DLL hash, schema records and 12 decoded flag references |
| Build | passed | Final Release x64 build, `build/skin-library-build-final.log` |
| Local behavioral run | passed | 23/23 CTest checks, `build/skin-library-ctest.xml` |
| Packaging | passed | Both installed EXEs and 2,309 image hashes match the source/build; `build/skin-library-artifacts.json` |
| Load/attach/runtime observation in CS2 | not run | No game process was opened during development |
| Server acceptance | not run | Cosmetic readback is not a server acceptance check |

Actual hands, sleeves, resource loading, each finish/pattern/wear combination,
team changes and respawn still require a consuming-game run. The earlier user
confirmation of Butterfly replacement is preserved as a separate observation;
it is not evidence that these newly added glove cases were accepted. If item
readback succeeds but the hands remain unchanged, the next discriminating check
is a bounded current-client trace of the glove-refresh path and resource state,
not an unverified viewmodel-event call.
