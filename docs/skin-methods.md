# Cosmetic application methods

Recorded on 2026-12-12. This is the current implementation map for the
[catalog and workflow](#catalog-and-workflow), including knives, weapon finishes, agents and
gloves. It records the methods behind the connected feature and the evidence
for them. Earlier Butterfly-only reports remain historical evidence.

observed: the user confirmed Butterfly model replacement after the stock-token
fix. The recorded local suite passed 23/23 checks. Neither observation establishes
visual acceptance of every catalog item. See [verification](#verification).

## Catalog and workflow

The offline browser has search, weapon/team and rarity filters, favorites and
wear/seed/StatTrak controls where supported. Select a card, edit its draft, then
Apply. Hold a gun while changing a knife model; agents and gloves wait for a
living T/CT pawn. Save loadouts in Settings > Profiles. Disabling a mode stops
new operations; it does not restore already changed game objects.

| Category | Entries | Supported definitions |
| --- | ---: | --- |
| Weapons | 1,456 | 35 firearms |
| Knives | 696 | 20 knife models, including Original/phase variants |
| Agents | 63 | Independent T/CT selections |
| Gloves | 94 | Eight glove types |

`assets/cosmetics/catalog.json` records the imported source SHA-256 values.
All 2,309 local PNGs are 384x256; the overlay performs no downloads. Keep the
source license and image ownership notice beside the catalog. Coverage is
relative to this snapshot. Regenerate through
`python scripts/import_cosmetic_catalog.py --images -1`; cached metadata lives
in `build/catalog-source`. The generated definition header preserves legacy
profile slots. The WIC/DX11 image cache permits 96 textures and three decodes per
frame, retains images referenced by the frame and clears on renderer teardown.
Missing assets display an explicit state. Narrow menus stack detail settings
below the card grid. The retained `--self-test-skins` checks an older artistic
3D preview, not this native application path.

## Selection, persistence and dispatch

```mermaid
flowchart TD
  A[Catalog card and draft settings] --> B[Apply commits normalized settings]
  B --> C[Config enables the selected Skins mode]
  C --> D[Skins::Update and one cosmetic controller]
  D --> E[Profile, bindings and owned inventory checks]
  E --> F[SDL main-thread callback and identity guards]
  F --> G[Fixed knife, paint, agent or glove operation]
  G --> H[Completion polling and state readback]
  H --> I[Visual checks in the consuming game]
```

[RenderTabSkins and Detail](../src/render/menu/tab_skins.cpp) edit a draft when
a card is selected. Apply commits the draft with `Config::MutateSettingsVoid`,
normalizes its numeric fields, enables its mode and requests `Skins::Retry`.
Card selection alone does not dispatch a game operation. Agent Apply stores a
team-specific definition; glove Apply stores its definition and finish together.

[ConfigManager](../src/config/config_manager.cpp) registers persistent fields,
normalizes candidate settings and calls `FeatureManager::SetEnabled`. Any one
of these four default-off switches can activate the feature:

| Mode | Profile switch | Selected values |
| --- | --- | --- |
| Knife model | `skinchanger_butterfly` | `skinchanger_knife_definition`; Butterfly is the legacy default |
| Weapon/knife finish | `skinchanger_enabled` | Per-definition paint, wear, seed, StatTrak and enabled state |
| Agent model | `skinchanger_agents_enabled` | `skinchanger_agent_t`, `skinchanger_agent_ct` |
| Gloves | `skinchanger_gloves_enabled` | `skinchanger_glove_definition`, `skinchanger_glove_paint`, `skinchanger_glove_seed`, `skinchanger_glove_wear` |

The first three finish slots preserve AK-47/M4A1-S/Glock profile keys; remaining
slots use `skinchanger_item_<definition>_*`. Profiles are saved through
Settings > Profiles. Loading starts from default cosmetic settings, so missing
keys in an old profile do not inherit enabled writes.

[Skins::Update](../src/features/skins/skins.cpp) calls `ButterflyModel::Tick`,
`TickPaint`, `TickAgent` and `TickGloves`. The controller's class name is
historical: all four operations share it and at most one pending call.

## Profile and binding discovery

[Resolve, Profile and BindingsCurrent](../src/features/skins/knife_model.cpp)
bind operations to a process instance and its mapped modules. The current
profile accepts client PE timestamp `1796674819`, image size `43606016` and
matching cosmetic schema values. Native signatures must match uniquely in
executable sections and begin at entries described by the PE exception table.
The controller verifies module-owned attribute names and direct executable SDL
exports. It rechecks bindings before dispatch. Unsupported or changed state
pauses with a diagnostic.

observed: the read-only static report records client SHA-256
`1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373`.
That hash is static provenance; the runtime gate uses PE identity, schema and
binding checks, rather than calculating this whole-file hash in the target.
The five native bindings and their instruction-level provenance are listed in
[the exact-client binding table](skins-main-thread-2000952.md#native-bindings-in-the-exact-client).
Their recorded RVAs are not live addresses; runtime adds the bound module base.

## Main-thread execution and object lifetime

[Dispatch](../src/features/skins/knife_model.cpp) creates one 8 KiB allocation:
4 KiB for code, changed from RW to RX before dispatch, and 4 KiB of RW result
storage. The generated scheduling thread calls
`SDL_RunOnMainThread(callback, userdata, true)`.
[QueueSkinProgram](../src/features/skins/skin_call_program.cpp) makes the callback
check `SDL_IsMainThread` before any cosmetic write. The scheduler calls SDL;
native game functions run inside that callback.

The callback rechecks captured pawn, entity system, weapon services, inventory
array and chunk roots, count/slot bounds, full handle including serial, entity
pointer and item definition. Agent and glove operations also require an owned
inventory item as an identity anchor. This matters because a queued callback
can execute after a weapon switch or pawn recreation.

The generated calls preserve the Win64 nonvolatile state they use and reserve
shadow space with stack alignment. Native attribute arguments use the third
argument slot, XMM2. The ABI fixtures execute the generated code locally to
check these contracts without opening CS2.

`Poll` requires scheduler-thread termination, a matching operation result and
`kSkinCallReturned` confirmation written after SDL's synchronous wait returns.
It then performs operation-specific readback. A timeout alone does not free
code that SDL could still call. The five-second threshold pauses automatic work
and retains resources. If completion stays unknown on overlay exit, the single
allocation remains until target exit. Failure after native mutation does not
claim rollback of engine state.

## Knife models

[FindHolsteredKnife](../src/features/skins/knife_inventory.cpp) traverses the
owned inventory and waits until a different valid weapon is active.
[CompatibleKnifeSubclass](../src/features/skins/knife_inventory.h) accepts the
recognized numeric or classname token for stock knives. The reported failure,
definition `59` with token `609768950`, was the classname form
`weapon_knife_t`; the former numeric-only recognition rejected it before any
model call. The [stock-token record](knife-subclass-tokens.md) preserves the
capture, hash derivation and regression.

`KnifeSubclass` derives the supported target's numeric token using the existing
MurmurHash2 seed `0x31415926`. The 20 supported target IDs come from
[the generated definitions](../src/features/skins/cosmetic_definitions.h).

[BuildButterflyModelProgram](../src/features/skins/knife_model_program.cpp)
performs this sequence:

1. Recheck captured identity, full handle, ownership slot, active weapon,
   definition and subclass.
2. Set the target definition and subclass.
3. Obtain static item data and its model path through the existing reference
   interface (item vtable slot 16 and static-data model-path slot 7).
4. Call `SetModel(weapon, modelPath)`, then recheck identity/equipment.
5. Call the current client's `OnSubclassIDChanged(weapon)`, then recheck again.

The call order is essential to the implemented refresh. The inspected native
handler compares the current weapon model with its separate HUD model; setting
the new model first exposes the mismatch to the following notification. A
model-only write or notification before SetModel does not provide this sequence.
The original incompatible subclass binding was replaced with the inspected
current-client callback. Local tests cover all 20 model targets; the user-run
confirmation concerns Butterfly in one session.

## Weapon and knife finishes

[TickPaint](../src/features/skins/knife_model.cpp) captures owned weapon instances,
including holstered ones, and looks up their enabled per-definition settings.
[BuildWeaponPaintProgram](../src/features/skins/skin_call_program.cpp) implements
the shared path for 35 firearms and 20 knife definitions:

1. Write the profile's fallback paint, seed, wear and StatTrak fields and set
   item ID high to `-1`.
2. Call the game's `SetAttributeValueByName` for the five attributes below.
3. Call native material clear/invalidate with `(weapon + 0x610, true)`.
4. Call native per-weapon regeneration with `(weapon, false)`.

| Attribute name | Third-argument representation |
| --- | --- |
| `set item texture prefab` | Paint kit converted numerically to float |
| `set item texture seed` | Seed converted numerically to float |
| `set item texture wear` | Wear float |
| `kill eater` | Raw StatTrak integer bits passed through XMM2; `-1` disables |
| `kill eater score type` | Raw zero integer bits |

These representations follow the inspected engine converter. In particular,
converting the StatTrak integer numerically to float would change its bit
representation. Attribute allocation and updates remain owned by the game.
The live path does not install a manually allocated attribute vector.

`PaintMatches` checks ownership, fallback fields and native paint/seed/wear
attributes through `InspectEconAttributes`. The attribute layout is gated by
this client profile: count at item + `0x210`, data pointer at + `0x218`, stride
`0x48`, attribute index at entry + `0x30`, current/initial values at + `0x34/0x38`.
Counts are bounded to 64; failed reads are not a match. Counter readback checks
the fallback value; this is not visual proof of StatTrak display/removal.

Original is an enabled selection with paint kit zero. It requests the same
native attribute/material update to reset paint already present. Merely
disabling an item stops future work and leaves the game's existing state alone.

## Agents

[TickAgent and AgentMatches](../src/features/skins/knife_model.cpp) select the
current team's catalog entry and wait for a living pawn with captured owned
inventory. [BuildAgentModelProgram](../src/features/skins/agent_model_program.cpp)
rechecks team and life, then calls the same SetModel binding on the pawn. The
validated `agents/models/*.vmdl` path is stored inside the pending code page,
which remains alive until the call completes.

Completion reads the scene-node model name and accepts the selected path or
its compiled `_c` form. Team selections are independent. Clearing a selection
stops future application; it does not restore the already changed pawn model.
Sleeve/resource readiness still needs a game-side observation.

## Gloves

[CaptureGloves and InspectGloveState](../src/features/skins/glove_state.cpp)
operate on `C_CSPlayerPawn::m_EconGloves`, an embedded `C_EconItemView` at pawn +
`0x17A0` in this profile. It is not a weapon entity. Weapon fallback offsets and
weapon regeneration cannot be reused on this item without addressing unrelated
pawn state.

[BuildGloveProgram](../src/features/skins/skin_call_program.cpp) rechecks team,
health and the captured definition/initialized state before mutation. It then:

1. Sets initialized false, the chosen glove definition, item ID high/low to
   `-1` and quality to `3`.
2. Uses the native setter for paint, seed and wear; gloves do not use StatTrak.
3. Sets initialized true and `m_bNeedToReApplyGloves` at pawn + `0x179D` to one.

observed: the exact DLL's schema and decoded flag readers/writers are retained
in `build/glove-field-inspection.json`. The [glove evidence table](#glove-evidence)
records field RVAs and native refresh references. No unverified viewmodel-event
invalidation or arbitrary account ID was imported from older references.

Readback checks definition, initialized state, IDs, quality and native
attributes 6/7/8. The game may have consumed the refresh flag already, so zero
after completion is acceptable. A matching item is not rewritten. All 94
catalog finishes map to the eight supported glove definitions.

## Glove evidence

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

## Failure handling

Each mode uses a 250 ms scheduling interval and at most three applications for
the unchanged tracked identity/selection. Pawn/item or selection changes reset
the applicable budget; explicit Retry resets attempt state and resolves bindings
again. Retry requested during an in-flight call is remembered until it finishes.
An error pauses the shared queue, so no second operation bypasses a failed one.

| Status or symptom | Meaning and next check |
| --- | --- |
| Switch to a gun | Knife is active; holster it and wait for the model operation |
| Unrecognized knife subclass | Captured token/definition pair is unsupported; retain the exact pair and client identity before updating recognition |
| Schema/profile mismatch or ambiguous binding | Inspect the actual client and refresh evidence; repeated Retry cannot repair a different build |
| Queue rejected / wrong thread | Callback was rejected or stopped before native writes; inspect SDL binding/queue results |
| Call returned but readback failed | Return alone did not establish the selected item state; preserve identity/attribute evidence |
| Model/subclass completion; check deploy and inspect | Informational completion, not a request to Retry; inspect each visual case |
| Glove attributes confirmed, refresh requested | Item state matched; inspect actual hands and resources separately |
| Call still running / completion unknown | Memory is retained; do not free callback code or force another call |

There is no automatic scalar fallback, executable client patch or partial
rollback after native calls. Recreating the item/player is the documented
recovery for unknown cosmetic state after a mutating call.

## Reference provenance

The supplied FemboyChanger source archive had SHA-256
`D46A4E8CC955297886EFFB2F26BD38836988AA1D702A23D8CA2C5597AD361297`.
It supplied the item-data/model-path interface lead (vtable slots 16 and 7),
not current-client compatibility. No license file was present; its programs
were not executed. The project owns its bounded integration. The retained
[current-client evidence](skins-main-thread-2000952.md) records independently
recovered bindings. Native-attribute reference revision
`1acbef8f711818326a402ca25142534cbf89017e` supplied an embedded-glove/setter lead;
its unverified viewmodel-event invalidation and arbitrary account ID were not
imported. Original historical reports remain available in Git at commit
`b1eebfb`; their earlier bindings and missing-integration claims are superseded.

## Verification

observed: the recorded cosmetic package passed the Release x64 build and 23/23
CTest checks. `build/skin-library-artifacts.json` records build/installed EXE
hashes, catalog hash and matching hashes for all 2,309 installed images.
`build/skin-library-ctest.xml` and the build/install logs preserve the outcomes.

synthetic: `skin_call` executes paint and Original reset for all 55 definitions
and all eight glove types against local native-call stand-ins. `knife_model`
executes all 20 knife targets. `cosmetic_catalog` covers the real catalog and
the local agent ABI. `glove_state`, `skins_config` and `skin_browser` cover
readback failures, profile save/load and actual WARP-rendered Apply controls.
These checks do not load game DLLs or attach to a game process.

Run from `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`:

```powershell
python scripts/inspect_cosmetic_calls.py --game 'F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive' --output build/cosmetic-call-inspection.json
python scripts/inspect_glove_fields.py --client 'F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive/game/csgo/bin/win64/client.dll' --output build/glove-field-inspection.json
cmake --build build --config Release --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
```

The static scripts require pefile 2024.8.26 and capstone 5.0.7. Inspection reads
installed files as data and records identity; it does not make an unsupported
client compatible. The build uses C++20/x64/MSVC and the project's existing
CMake configuration. Run the installed app through
`build/Release/GenesisLauncher.exe`.

The retained build records describe their own milestones. Current maintenance
results live in [HANDOFF.md](HANDOFF.md). New cosmetic game-side observation,
individual HUD/animation cases and lifecycle transitions remain not run. The
[user confirmation](skins-main-thread-2000952.md#user-run-result-on-2026-12-12)
is scoped to Butterfly replacement. Client updates require fresh schema/binding
evidence and affected checks.
