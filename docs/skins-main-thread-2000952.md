# Cosmetic main-thread integration: client 2000952

The subsequent [skin library extension](skin-methods.md) adds the image browser,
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
| Glove visual-state update | `0xC608A0` | Win64 `void(state*)`, state at pawn + `0x15F8`; native caller `0xC63AA4`/`0xC63AAB`; constructor/owner and material path are recorded in [the glove repair evidence](skin-methods.md#gloves) |
| Default-glove bodygroup switch | `0x795F60` | Win64 `void(pawn*, bool showDefault)`; false selects the current model's named hide-default choice before glove update |
| Default-glove query | `0x789210` | Win64 `bool(pawn*)`; checks default first/third-person choices; used after update to distinguish resource-pending state |

The later glove visual-update binding is additionally recorded in
`build/glove-visual-analysis/cosmetic-call-inspection.json` and `glove-fields.json`.
The updater-only stage did not establish the first-person fix. The later
[bodygroup repair](glove-bodygroup-repair-2026-12-12.md) adds the two bindings
above, exact-client reconstruction and bounded resource/model handling. The
user confirmed successful glove replacement on 2026-12-12; retained callbacks,
readback and model observations are recorded separately from that visual report.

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

## Execution and validation

The complete four-mode call order, guards, lifetime and readback contract lives
in [skin-methods.md](skin-methods.md). Build, tests and installation commands
live in [DEVELOPMENT.md](DEVELOPMENT.md); latest results live in
[HANDOFF.md](HANDOFF.md). This file owns exact-client provenance and the bounded
user observation above rather than duplicating those methods.

The initial integration passed 12 local tests; later cosmetic and gameplay
milestones passed 23 and 24 respectively. Those are historical results, not
new live runs. The inspectors use pefile 2024.8.26 and capstone 5.0.7. Re-run
static binding/schema validation after a client update. No build result proves
render-phase synchronization, protection behavior or server acceptance.
