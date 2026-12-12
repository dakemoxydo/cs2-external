# Native default-glove bodygroup repair

Recorded 2026-12-12. Working directory for all commands below:
`C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

## Result and limits

Source implementation and Release x64 packaging are complete. The installed
`build/Release/cs2overlay.exe` has `diagnostics_only: false`; Apply performs the
native cosmetic operation again. The user confirmed that the delivered glove
change worked on 2026-12-12. The requested repair is **complete for the reported
appearance failure**. A retained user-operated session also records three
successful glove callbacks and a glove refresh after an agent change. Broader
compatibility/lifecycle coverage remains partial; see the scope below.

No agent-operated target execution was performed. The earlier read-only sessions
remain baseline evidence, distinct from the later user-operated acceptance.

observed: the previous callback changed the embedded glove item and called the
native glove updater, but never hid the current agent model's default gloves.
Static reconstruction of the installed client establishes a native default-glove
gate and a separate function that switches the current model's named bodygroup.
This is a concrete implementation gap. The baseline did not record its bodygroup
choice. The subsequent result supports this repair, without inventing a measured
before-fix bodygroup value or attributing the unmeasured animation slowdown.

## User confirmation and preserved runtime evidence

observed: after receiving the active package, the user wrote
`GJKEXBKJCM JNKBXYJ` (Russian keyboard decoding: "It worked great") and asked to
preserve the successful method in documentation. This is the visual acceptance
source. It is not a separate visual verdict for every selection, agent or animation.

The session `20261212T123805507Z-29172-1` was read from
`build/Release/logs/gloves-20261212T123805507Z-29172-1.jsonl`. Because the original
log was still growing, a fixed prefix was preserved unchanged under
[docs/evidence/glove-success-2026-12-12.jsonl](evidence/glove-success-2026-12-12.jsonl),
with a [portable summary](evidence/glove-success-2026-12-12.json).
The frozen prefix has 127 valid records, contiguous sequences 1..127 and 98
snapshots, from 15:38:05.508 to 15:40:16.603 Europe/Moscow on 2026-12-12
(`12:38:05.508Z`..`12:40:16.603Z`). SHA-256:
`C76AEDB1531B88127B18FCC7F378C5538C478B5B9E3752E35F69C20DCF0CE19C`.
There is no session-end marker in this prefix; it is not a claim that the whole
session was captured. Raw `awaiting_user` fields were preserved; the later chat
confirmation is recorded separately rather than rewriting diagnostics.

| Recorded glove operation | Evidence sequences | Result after callback/readback |
| --- | --- | --- |
| 2: Broken Fang Gloves / Jade, definition 4725, paint 10085 | Request 7; callback 9; readback 10 | Attempt 1, return/exit 0; defaults hidden; 30 subsequent snapshots of `glove_brokenfang.vmdl` |
| 4: Specialist Gloves / Pillow Punchers, definition 5034, paint 1438 | Request 47; callback 49; readback 50 | Attempt 1, return/exit 0; defaults hidden; 27 subsequent snapshots of `glove_specialist.vmdl` |
| 7: same Specialist finish after changing agent | Request 92; callback 94; readback 95 | Attempt 1, return/exit 0; defaults hidden; 30 subsequent snapshots of the Specialist model |

All three requests are team 2, seed 0, wear approximately 0.06. The first two
use `agents/models/tm_phoenix/tm_phoenix.vmdl`. An agent callback at sequence 88
returned 0; the next glove request records
`agents/models/tm_jungle_raider/tm_jungle_raider_variantb2.vmdl`. The selected
glove item already matched, yet the controller performed `explicit_refresh`.
This establishes one live alternate-agent reapplication at the state/callback
level. The first-person arms subsequently carry that agent path, while the
separate glove entity retains the selected Specialist model.

Across the prefix, both actor resolvers report world gloves missing in two
initial snapshots and captured in 95 snapshots. At sequence 89, during the
agent transition, the native resolver captured the actor while the SDK resolver
reported `actor_identity: changed_during_capture`. This transient unavailable
result is retained, not counted as a successful SDK capture. All 98 top-level
snapshots have captured roots and active mode; nested availability remains separate.

The last item snapshot has current paint attribute 6 equal to 1438 and historical
initial value 10085. This live example supports retaining current-value readback
instead of requiring the historical initial value to match a new finish.

Six total callbacks returned 0: three gloves plus one knife, paint and agent
callback. Those other returns do not establish their individual visual outcomes.
The prefix contains no resource-pending outcome or controller-error event; it
does not establish the absence of later events. The delivered/installed file
hash below was rechecked unchanged during documentation. The loaded overlay
image itself was not independently hashed in this session.

## What made the repair reproducible

1. Read-only baselines separated successful item/actor acquisition from applying
   cosmetics. A Phoenix arms model was an observation, not a required glove asset.
2. The exact installed DLL supplied the default-glove gate and switch. The
   updater alone could create then lose econ gloves while defaults stayed selected.
   Hiding defaults before the update is the material missing stage addressed here.
3. Native named choices preserve the model's first/third-person variant. Model
   paths and numeric bodygroup choice indices are not hardcoded to an agent.
4. The embedded `m_EconGloves` item uses native attributes and current-value
   readback. Weapon fallback fields and historical initial values are not substituted.
5. The existing guarded SDL main-thread callback keeps identity, call ABI,
   completion and code lifetime connected. No detached write loop is needed.
6. Explicit model/team invalidation reapplies gloves even when their item values
   survived an agent replacement. The retained operation 7 demonstrates this case.
7. Pending resource state and disappeared actors use a one-second delay and the
   same three-attempt budget. Attribute matches alone do not claim visual success.
8. Category-specific Apply preserves knife state. The earlier shared Retry reset
   was removed; its relationship to animation speed is still not measured.
9. The delivered package explicitly uses diagnostics-only OFF. Unique bindings,
   exact-client reconstruction, callback fixtures, installed-mode inspection and
   matching artifact hashes distinguish a reproducible build from a stale binary.

Canonical implementation anchors:
[native callback](../src/features/skins/skin_call_program.cpp),
[binding/controller/model invalidation](../src/features/skins/knife_model.cpp),
[current-value readback](../src/features/skins/glove_state.cpp),
[refresh request routing](../src/features/skins/skins.cpp),
[category-specific Apply](../src/render/menu/tab_skins.cpp),
[callback regression fixtures](../tests/skin_call_program_tests.cpp), and
[native reconstruction script](../scripts/inspect_glove_bodygroups.py).

## Exact-client method

observed client SHA-256:
`1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373`.
PE timestamp `1796674819`, image size `43606016`, client version previously
identified as `2000952`. All addresses below are client image RVAs.

| Binding or evidence | RVA | Contract / observation |
| --- | --- | --- |
| Default-glove switch | `0x795F60` | Win64 `void(pawn*, bool showDefault)`; false selects the corresponding `*_hide_default_gloves` choice |
| Default-glove query | `0x789210` | Win64 `bool(pawn*)`; checks both named default choices |
| Named bodygroup setter | `0x9634E0` | Resolves group and choice on the current model; called at `0x7960C6` |
| Group token | `0x2211D00` | `0x3C74EB85`, `first_or_third_person` |
| First-person choice initializers | `0x8E9D0`, `0x8EA00` | `firstperson_default` / `firstperson_hide_default_gloves` |
| Third-person choice initializers | `0x8EA30`, `0x8EA60` | `thirdperson_default` / `thirdperson_hide_default_gloves` |
| Updater default gate | `0xC6097E` | Calls the default-glove query |
| Updater resource-failure fallback | `0xC61568` / `0xC6156D` | Passes true to the default-glove switch |

`scripts/inspect_glove_bodygroups.py` records decoded logical functions, chained
unwind ranges, string initializers and 22 instruction checks in
`build/glove-bodygroup-fix/bodygroups.json`. Its exact-hash gate rejects changed
images before interpreting private instructions. pefile `2024.8.26` and capstone
`5.0.7` were used. The runtime resolver checks unique executable signatures,
unwind entries and the existing PE/schema profile. Its signature check now
accepts a signature crossing a chained unwind range, rather than incorrectly
requiring the first range to cover the entire logical prologue.

Research lead: [DemoTools2's default-glove bodygroup handling](https://github.com/janglijoshi/DemoTools2/blob/38c199942d7e3745a29aa589e536faaf51c30461/src/skins.cpp#L1250),
revision `38c199942d7e3745a29aa589e536faaf51c30461`, observed 2026-12-12.
Only source was read. Its DLL was not built or loaded. The exact native switch
above was reconstructed independently from the installed client. No old offsets,
scene-event edits, animation settings or detached update loops were imported.

## Connected behavior

`BuildGloveProgram` runs on the existing guarded SDL main-thread callback:

1. Validate captured pawn/team/life, embedded item and visual owner.
2. Set the selected definition, IDs, quality and native paint/seed/wear attributes.
3. Call `SetDefaultGloves(pawn, false)` for the current model.
4. Request refresh and call the native visual updater on pawn + `0x15F8`.
5. Query defaults again and inspect the resulting handle. Restored defaults or
   either absent-handle sentinel return `kGloveVisualPending`, distinct from success.

The controller verifies item readback even for a pending result, waits one second
and allows at most three attempts for the same selection/model/team. A confirmed
actor disappearing later uses that same budget. Failed actor/model reads remain
unavailable; they do not prove absence or trigger blind writes. A callback that
finishes after a timeout does not resume paused automatic work.

Glove state tracks the actual pawn model and team. A changed agent/model resets
its glove application state, including after this controller changes an agent.
There is no Phoenix path, hardcoded bodygroup choice index or T/CT-specific
function. Models still need the native resources and bodygroup contract; support
for arbitrary third-party models has not been demonstrated.

Apply requests a category-specific `CosmeticRefresh` mask. Glove Apply preserves
the remembered knife, paint and agent application state. Explicit Retry still
refreshes all modes. This removes the observed shared-reset behavior; the cause
of the reported animation slowdown remains unmeasured.

## Verification

| Named check | Status | Evidence |
| --- | --- | --- |
| Static native bodygroup reconstruction | passed | 22 instruction checks and four named-choice initializers; `bodygroups.json` |
| Static binding discovery | passed | Eight unique executable/unwind-entry signatures and native call sites; `cosmetic-call-inspection.json` |
| Synthetic wrong-version rejection | passed | Modified input hash rejected before private instruction decoding |
| Regression characterization | passed | The new default-visible fixture failed against the previous callback before the repair |
| Build | passed | MSVC Release x64 overlay, native-call test, browser and menu-preview targets |
| Behavioral run: local synthetic callbacks | passed | Eight definitions, both teams, hidden defaults, native resource fallback, both missing-handle sentinels, recovery, stale guards and queue/thread rejection |
| CTest suite | passed | 6/6 in 13.14 seconds; `glove-bodygroup-fix/ctest.xml` |
| Browser interaction check | passed | Category-specific Apply masks and explicit Retry; `--no-captures`; no target access |
| Packaging / compiled mode | passed | Built/installed SHA-256 match; installed mode is active; `artifacts.json` / `install.log` |
| Runtime observation: user-operated native glove callbacks/readback | passed | Frozen sequences 7/9/10, 47/49/50 and 92/94/95; native gate false and model captures |
| Runtime observation: user-reported first-person glove change | passed | User confirmation in the current chat after delivery; no independent image capture |
| Runtime observation: alternate T-agent reapplication | passed | Agent callback 88, glove request/readback 92/95, following agent/glove model snapshots |
| Runtime observation: agent-operated target execution | not run | Documentation analysis reads retained files only |
| Runtime observation: CT, all agent/model combinations, respawn and resource-pending recovery | not run | Not established by the retained prefix/user report |
| Runtime observation: animation-rate comparison | not run | No matched durations or frame-time measurements supplied |
| Protection response | not exercised | No protection assessment |

The full UI/render suite was not run. The browser check renders an offline
interaction fixture with captures disabled; it does not establish game visuals.
Model/team invalidation and the controller retry ceiling received static review;
the callback fixtures do not execute the live controller's scheduling loop.

Exact commands used for the final source and package:

```powershell
python scripts/inspect_glove_bodygroups.py --client 'F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive/game/csgo/bin/win64/client.dll' --output build/glove-bodygroup-fix/bodygroups.json
python scripts/inspect_cosmetic_calls.py --game 'F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive' --output build/glove-bodygroup-fix/cosmetic-call-inspection.json
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 -DCS2OVERLAY_MUTATE_BINARY=OFF -DBUILD_TESTING=ON -DCS2OVERLAY_BUILD_TESTS=ON -DCS2OVERLAY_COSMETIC_DIAGNOSTICS_ONLY=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build build --config Release --target cs2overlay cs2overlay_skin_call_tests cs2overlay_skin_browser_preview cs2overlay_menu_preview --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release -R '^cs2overlay\.(skin_call|glove_state|glove_diagnostics|skins_config|cosmetic_catalog|launcher_session)$' --output-on-failure --no-tests=error --output-junit glove-bodygroup-fix/ctest.xml
& .\build\tests\Release\cs2overlay_skin_browser_preview.exe build/glove-bodygroup-fix/browser-interactions --no-captures
cmake --install build --config Release --prefix build/Release
& .\build\Release\cs2overlay.exe --diagnostic-info
```

The first parallel build stalled before producing updated targets and was
interrupted. Reconfigured with disconnected dependencies, sequential MSBuild
and `/nodeReuse:false`; that build completed. The final incremental build after
the handle/paused-completion additions rebuilt the three affected targets and
passed. The initial failing regression used the old callback, not the final binary.

Glove acceptance build SHA-256 (before the later preview visibility fix):
`A5EC7D5C04A46645D173820D90E7B8CA1E47D923D80EBC6D6BD6849E10B33645`.
That exact executable is also preserved as
`build/preview-restore/cs2overlay-gloves-confirmed-before.exe`. The subsequent
[UI-only preview restoration](menu-layout.md#restored-esp-and-chams-preview-visibility)
has its own artifact hash and leaves the glove implementation unchanged.

## Reproduction and rollback

Start `build/Release/GenesisLauncher.exe`, join a map with a living T/CT pawn
and an owned weapon, select the glove finish and press Apply once. Retain the
new JSONL archive for any future regression or additional coverage. The user has
confirmed the reported appearance fix; native query/handle/readback checks alone
still do not prove pixels or establish measured animation speed.
No screenshots or video are needed. Recheck all bindings after a game update.

The prior installed read-only executable was preserved as
`build/glove-bodygroup-fix/cs2overlay-read-only-before.exe`, SHA-256
`F2E66BCE53811E64C327BC2DC2F66531B555D0172CAE544B65218154DC69BCDF`.
Its `--diagnostic-info` reports `diagnostics_only: true`. To restore that package,
close the overlay first, then run:

```powershell
Copy-Item -LiteralPath 'build/glove-bodygroup-fix/cs2overlay-read-only-before.exe' -Destination 'build/Release/cs2overlay.exe'
```

Restoring an executable does not undo native engine state already changed in a
running session. A fresh game process supplies the earlier baseline state.
