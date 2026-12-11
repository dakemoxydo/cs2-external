# Cosmetic main-thread integration: client 2000952

The subsequent [skin library extension](skin-library.md) adds the image browser,
55 finish slots, 20 knife targets, team-specific agents and eight glove types.
The [current methods reference](skin-methods.md) connects all four modes and
records the latest local verification. This document
preserves the original binding evidence and earlier user Butterfly observation;
those observations do not establish acceptance of the newly added targets.

Initial implementation record: 2026-12-11; user-run result added on 2026-12-12.
This is the current source contract. It supersedes the
missing source-integration statuses in the earlier Butterfly/installed-client
reports. Source implementation, static validation and local execution tests
remain distinct from consuming-game acceptance. The development agent did not
open, attach to or modify CS2; its installed game inspection was read-only.
The later user-operated session is recorded separately below.

## User-run result on 2026-12-12

observed: after installing the [stock knife token fix](knife-subclass-tokens.md),
the user supplied capture
`codex-clipboard-3334c8bb-18b2-415d-bcdb-8d3f6a09401b.png` and reported that the
knife had changed and everything worked. The capture shows:

> Native subclass/HUD notification and model update returned on the main thread. Check deploy and inspect.

This is a normal completion status. In `ButterflyModel::Impl::Poll`
(`src/features/skins/knife_model.cpp`), it follows confirmed SDL return,
a successful operation result and readback of the knife identity, definition
and subclass. `Check deploy and inspect` is a reminder to inspect those
animations; it is not an error and does not require Retry by itself.

| Named check | Status | Evidence and scope |
| --- | --- | --- |
| User-operated Butterfly model replacement | `passed` | User reports the knife changed and worked in this session. The status capture supports completed calls/readback; geometry is supported by the user's report. |
| Main-thread completion status | `passed` | Exact status visible in the supplied capture; no independent process trace was collected. |
| HUD selection icon, deploy, slash and inspect individually | `not run` | No separate outcomes, motion capture or per-case results supplied. The general success report does not enumerate these checks. |
| Weapon-finish paint, wear, seed and StatTrak | `not run` | The report concerns the knife replacement and does not identify a weapon-finish test. |
| Repeated updates, death/respawn, round transition and client restart | `not run` | No repeated-session or lifecycle results supplied. |
| Exact client / executable identity for this user session | `not run` | The screenshot contains no version, hash or binding log. The previously recorded static profile is not a new measurement of this session. |
| Agent-operated target execution | `not run` | No new target execution was performed for this documentation update. |

The model-change result is confirmed by the user for this session. The broader
model/material/HUD/animation acceptance unit remains `partial`, with the
unreported cases listed above. The existing profile checks and experimental
label remain appropriate; no cross-build or protection-response claim follows
from this observation.

## Identity and provenance

observed: `game/csgo/steam.inf` identifies ClientVersion `2000952`, patch
`1.42.0.1`. Client SHA-256:
`1891432873ACA046F415471BEC2415410CBA73C44BAA9713DB42C37F05475373`.
The runtime profile accepts PE timestamp `1796674819`, image size `43606016`,
unique executable/unwind-entry patterns and the matching cosmetic schema.
Other profiles pause; there is no silent active-only fallback.

observed: `game/bin/win64/SDL3.dll` has SHA-256
`E7C0C22AAADC2836242BA001AA488773ECEB4609005A7F02464206CA59A86481`, PE
timestamp `1784560675`, image size `2912256`. Both `SDL_RunOnMainThread` and
`SDL_IsMainThread` are direct executable exports in this file. Runtime export
lookup reads the bound target PE; it does not assume matching ASLR bases in
two processes or load the game DLL locally.

The official [SDL contract](https://wiki.libsdl.org/SDL3/SDL_RunOnMainThread)
permits calling the queue API from any thread and supports waiting until a
main-thread callback finishes. It runs queued callbacks during event processing.
That contract does not by itself establish the correct phase of a CS2 render
frame. The [OpenChanger implementation](https://github.com/realmaximg/OpenChanger)
provided the SDL research lead; its broader implementation was not imported.

The native attribute-setter research source was cloned, not executed, into
`build/reference/native-attributes`, revision
`1acbef8f711818326a402ca25142534cbf89017e`.
Its [function declarations](https://github.com/madiskoivopuu/cs2skinchangermenu/blob/1acbef8f711818326a402ca25142534cbf89017e/cs2skinchangermenu/memory/gamefuncs.h)
supplied a lookup lead. Its old setter pattern had no match in this client;
the actual current setter was recovered independently from native call sites.
No compatibility claim is based on that repository's age or comments.

## Native bindings in the exact client

All values below are file RVAs, not live addresses. Runtime addresses add the
bound module base. `build/cosmetic-call-inspection.json` records actual bytes,
source/file hashes, unique pattern matches, function-entry checks, native
relative-call destinations, attribute strings and SDL export results.

| Binding | RVA | ABI / provenance |
| --- | --- | --- |
| SetModel | `0x964650` | `void(entity*, const char*)`; archive model path and matching current executable entry |
| OnSubclassIDChanged | `0xB01690` | `void(entity*)`; registration/string cross-reference from earlier inspection; calls `0x2089A0` then virtual notification `+0x640` with reason `1` |
| SetAttributeValueByName | `0x11A31F0` | `void(item*, const char*, float)`; third argument in XMM2; adds item-relative `0x208` then calls native list setter `0x11A2E20` |
| Material clear/invalidate | `0x14E90E0` | `void(weapon+0x610, bool)`; native call at `0x829ECB`, bool `true` |
| Per-weapon regeneration | `0x802230` | `void(weapon*, bool)`; native call at `0x829ED5`, bool `false`; implementation reads DL |

observed: the engine's fallback-to-attribute converter at `0x11417BD` reads
paint/seed/wear/StatTrak at `0x18A8/0x18AC/0x18B0/0x18B4` and calls the same
setter. Paint and seed use numeric float conversion; the integer StatTrak
attribute uses raw integer bits in XMM2. The generated paint operation preserves
that distinction. Disabling StatTrak uses the existing `-1` sentinel; its visual
removal after an enabled configuration remains a named manual acceptance case.

Attribute-name strings use these verified module-owned RVAs:
`0x1D124F0` (paint), `0x1CF5BF0` (seed), `0x1C08280` (wear),
`0x1CF5038` (kill eater), `0x1CF5C08` (score type). They remain valid with the
module rather than being freed with a temporary callback page.

## Connected execution

`Skins::Update` delegates all four independent cosmetic modes to one
controller in `knife_model.cpp`; the class/file name is historical. The
controller opens one process-instance-bound handle with cosmetic-call rights,
owns at most one pending operation and polls completion on later updates.
The parameter-only mode now also requires call rights for native attributes
and material regeneration. All four switches remain default-off. Legacy profile
keys retain their meanings; the added agent/glove keys are listed in the
[methods reference](skin-methods.md#selection-persistence-and-dispatch).

The scheduling thread calls only SDL. The callback first checks
`SDL_IsMainThread`, then validates pawn/system roots, services, array/chunk
mapping, count/slot bounds, full handle/serial, instance and item definition.
These checks execute again after queueing, before the first mutation. A queued
weapon switch/respawn therefore cannot rely solely on an old host-side capture.

For Butterfly, item definition/subclass are updated, the model path is obtained
from item data, SetModel runs, identity/equipment are rechecked, then the native
subclass notification runs and identity/equipment are checked again. The native
knife handler at `0x81FF10` compares the weapon's current model with its separate
HUD model and can retire that HUD entity when they differ. Setting the model
before notification makes the changed model available to that comparison.
This is a connected native refresh path; it is not visual proof that a HUD icon
or every deploy/slash/inspect animation has updated.

For owned instances of the 55 supported firearm/knife definitions, the callback writes validated
fallback fields and asks the game's native setter to create/update paint, seed,
wear and counter attributes. It then invokes the native per-item material
clear/regeneration sequence. It does not publish an external vector, invent a
vtable, free game-owned attributes or patch executable client instructions.
Returned paint operations require fallback and paint/seed/wear attribute
readback plus identity validation. Native allocation failure or changed state
therefore cannot be reported as a verified finish.

Calls are limited to three applications for an unchanged knife identity or
weapon/configuration, with 250 ms scheduling intervals. Changing a finish or
explicit Retry resets its attempt state. Retry is remembered during an in-flight
call but does not replace it. The original scalar transaction/active-weapon
utilities remain compiled and tested; the current native path does not use
their rollback as a substitute for restoring engine state.

## Lifetime and failure behavior

One allocation contains a 4 KiB RX code page and a separate 4 KiB RW result
page. A callback-return flag alone is insufficient to release it: the scheduler
records confirmation only after SDL's synchronous wait returns. The controller
requires scheduler-thread termination and that confirmation before release.
An abnormal scheduler exit without confirmation retains the allocation because
SDL may still own a queued callback.

The five-second observation threshold pauses automatic work and retains memory;
it does not cancel a callback or terminate a thread. Disabling stops new work.
An already queued callback can still finish. If all Skins modes are disabled,
polling can be deferred until re-enable or overlay shutdown. If completion
remains unknown at overlay exit, the single 8 KiB allocation remains until game
exit. No unbounded series of abandoned calls is queued.

Failures after native mutations do not claim rollback. Restarting/rejoining so
the game recreates the item is the recovery path for unknown cosmetic state.
Module unload/shutdown races, resource readiness, reentrancy and exact timing
within a live game/render frame remain runtime limitations to validate.

## Verification

The commands and local results in this section describe the 2026-12-11
implementation checkpoint. The later [token-fix verification](knife-subclass-tokens.md#verification)
records 16/16 CTest checks and the replacement executable hash. User-operated
acceptance is recorded above; it is distinct from these development checks.

Working directory: `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

```powershell
cmake --build build --config Release --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release --output-on-failure --no-tests=error
python tests/skin_schema_inspector_tests.py
python scripts/inspect_cosmetic_calls.py `
  --game 'F:/SteamLibrary/steamapps/common/Counter-Strike Global Offensive' `
  --output build/cosmetic-call-inspection.json
cmake --install build --config Release --prefix build/Release
```

synthetic: `cs2overlay.skin_call` executes the generated scheduler/callback
inside its own process. A worker queues to a controlled main-thread fixture
and waits for completion. It covers native paint argument order, float/integer
encoding, queue rejection, wrong-thread rejection, queued root/serial/definition
changes, operation error propagation and mapped-export failure classes.
It does not load SDL or open CS2. The test has a 15-second CTest ceiling.

synthetic: the model-order regression failed before the order repair with
`Subclass/model call order, Win64 ABI or arguments failed`. It now requires
the native notification fixture to observe the already changed model, and
checks identity/equipment changes after the notification. The local fixture
does not recreate a real game HUD entity.

| Requested unit | Status | Boundary |
| --- | --- | --- |
| Main-thread cosmetic source path | `complete` | Connected SDL scheduling, callback guards, completion and retention |
| Native paint/material source path | `complete` | 55 firearm/knife definitions; native setter and per-item regeneration, including Original reset |
| Native knife notification source path | `complete` | Current callback, corrected model/notification order and guards |
| Agent/glove source paths | `complete` | Team-specific SetModel; embedded glove attributes and the game's refresh flag; see current methods reference |
| Consuming-game model/material/HUD/animation result | `partial` | User-confirmed knife model replacement on 2026-12-12; individual HUD/animation, material and lifecycle cases remain unreported |

| Named check | Status | Evidence |
| --- | --- | --- |
| Static call-profile check | `passed` | Five unique executable entries, four decoded native calls, strings and SDL exports |
| Release x64 build | `passed` | MSVC/C++20, SDK 10.0.26100.0, binary mutation disabled |
| Initial local CTest suite | `passed` | 12/12 at the original main-thread milestone; the later cosmetic package records 23/23 in `build/skin-library-artifacts.json` |
| Offline inspector unit tests | `passed` | 10/10 synthetic Python cases |
| Workspace packaging | `passed` | Build and installed executable hashes recorded in `build/cosmetic-artifacts.json` |
| Agent-operated CS2 attach / behavioral run | `not run` | No target process was accessed by the development agent; the later user-run result is recorded separately above |

Protection response: `not exercised`, independently of the checks above.

For user-run acceptance, preserve the binding log first (logger initialization
truncates the old log). On a local map, hold a gun, enable Butterfly, wait for a
returned-call status, then check geometry, selection icon, deploy, slash and
inspect separately. For each enabled weapon finish, check the selected paint,
seed/wear and StatTrak enable/disable, including an already held item. Repeat
switching, death/respawn, round transition and disabling/unloading. Record the
actual client hash and outcome for each case. The existing user confirmation
establishes model replacement in one session; extend that record only with
observations for the remaining named checks.
