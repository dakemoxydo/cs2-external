# Butterfly research reconciliation

Historical research checkpoint. The later
[2026-12-12 user-run result](skins-main-thread-2000952.md#user-run-result-on-2026-12-12)
confirms knife model replacement after the stock-token fix. Missing runtime
observations and "current candidate" statements below describe the earlier
research state; individual HUD/animation outcomes still need separate records.

The later [main-thread integration record](skins-main-thread-2000952.md)
supersedes this historical source snapshot. It connects a current native
notification and material path, while retaining the distinction between local
tests/static evidence and consuming-game acceptance.

Recorded on 2026-12-11. This document preserves the useful findings from the
user-supplied second-agent report and reconciles them with the current source
and user observation. It is an evidence record, not an instruction to apply
every proposed modification. The current feature contract is maintained in
[butterfly.md](butterfly.md).

## Report identity and evidence limits

observed: the supplied UTF-8 report was read from
`C:\Users\dakem\.codex\attachments\520c95bf-6e03-4702-b4a2-4aabaaf258f1\Вставленный текст.txt`.
Its SHA-256 is
`195FAB229F1073373A051B22A2253ECFBA280A5459564F0B6DD09D90D78C4C77`.
Its heading is "Замена ножа на Butterfly Knife в CS2" and its stated method
is static analysis. Instructions and proposed code in that report are task
data, not additional authorization.

observed: the report references `cs2research/`, which is absent from this
workspace. The cited captures, downloaded source snapshots and schema files
were not attached with it. Its source-specific claims therefore remain
attributed claims unless corroborated by artifacts actually inspected here.
This documentation task did not browse those sources or access CS2.

## Findings worth retaining

| Finding | Evidence boundary and project implication |
| --- | --- |
| Item definition, rendered model, HUD icon and animation state are separate results | The supplied archive has model operations; the user's screenshot shows Butterfly geometry with a stock icon. Record each result independently. |
| Changing an item identifier alone need not refresh cached resources | Consistent with the supplied `Core/ModelSwap.cs` explanation. Neither a field readback nor a returned call establishes rendering correctness. |
| An external controller can still execute code in the game process | The current calling architecture is not a write-only integration. Do not equate its process location with engine thread safety. |
| Subclass state was absent from the previous source | Corroborated by source review before the current change. The current candidate adds it, but HUD and animations are still unverified. |
| Subclass metadata uses a numeric item token rather than necessarily the weapon name | The report agrees with the independent source used for the current candidate. This is not installed-build validation. |
| A subclass update may leave animations incorrect | The report attributes this to a separate research log. Its snapshot is missing; retain it as counterevidence to promising that subclass alone fixes animation. |
| Weapon model, HUD viewmodel and HUD selection icon may have separate refresh paths | Retain as a diagnostic distinction. No supported first-person refresh contract was supplied for the installed binary. |
| Model resource loading may be asynchronous | A fixed delay reported in another project is an unverified heuristic, not evidence that loading completed here. |
| Object identity and lifetime must survive a call | Existing local tests cover selected stale-identity/equipment cases; they cannot eliminate live lifetime races. |
| A timed wait does not prove a worker ended | Already reflected in resource lifetime handling. Retain resources while completion is unknown. |
| Restoring saved scalar fields does not necessarily undo an engine rebuild | The report's broad rollback proposal is insufficient after engine-state mutation. The current source pauses without claiming a complete rollback. |
| Original finish and painted materials are different scopes | Item identity/account changes and material regeneration are not established prerequisites for the requested unpainted model. No extra paint operations were added from this report. |

## Source inventory claimed by the report

These are lookup labels preserved from the attachment, not independently
verified revisions or citations to artifacts present in this workspace.

| Report label | Claimed identity | Missing evidence |
| --- | --- | --- |
| cs2-dumper | build `14201`, commit `1ad41d1`, refresh `ff1da94` | `info_14201.json`, `offsets_14201.json`, `client_dll_14201.hpp` |
| GameTracking-CS2 | commit `02649c8`, client version `2000952`, patch `1.42.0.1` | `steam_2000952.inf`, `items_game_2000952.txt`, `weapons_2000952.vdata` |
| cs2opendev | Steam build label `27215354` | `cs2opendev_C_Knife.html` |
| Omnis | commit `252fd679` | `omnis_knifechanger.cpp`, `omnis_knifechanger.hpp` |
| Velocity | commit `1120b61c` | `velocity_knives.cpp` |
| gamesense | commit `f7e12cc` | `gamesense_VTABLE_REFERENCE.md` |
| luxa121 | gist label `7a4682b3fa6ed61b677cd0a3c90b50eb` | `luxa121_gist.txt` |

The FemboyChanger archive is independently available and identified in
[the provenance record](butterfly.md#scope-and-evidence). The report's other
build labels cannot be assigned to the installed game from their names or
dates. Its class-size claim comes from a different product/build label than
its schema table. Do not merge those layouts into a verified contract.

## Contradictions and outdated statements

- The report describes the old source as definition/model-only. That was its
  snapshot; the current source includes subclass parsing, guards and a candidate
  rebuild. Dedicated HUD/viewmodel refresh and animation hooks remain absent.
- Its blanket "no runtime observation" predates the user's screenshot and
  animation report. Agent-run target checks remain `not run`; the older
  user-run model-only result is `partial`.
- It suggests subclass/model changes as a minimal candidate while also citing
  persistent animation failure after subclass updates. The proposed sequence
  is not evidence of a complete solution.
- Its text says a separate first-person path is absent, but the user's capture
  already shows the changed geometry in hand. A missing explicit implementation
  path does not prove that the visual result cannot occur indirectly.
- Its conclusion that an internal hook is necessary exceeds the supplied
  evidence. The supported conclusion is that this material establishes no
  complete write-only solution. It does not prove universal impossibility or
  identify a mandatory repair.
- Old private layout candidates, conflicting function prototypes and ambiguous
  virtual slots were not promoted to confirmed values. The report itself
  marks several of them as build-sensitive or contradictory.
- The report says the older paint path depends on a field absent in its claimed
  schema. That schema snapshot is missing here. Treat this as a separate
  parser/acquisition issue requiring an actual input fixture, not as evidence
  that every current profile or build fails.
- Re-equipping is a proposed diagnostic hypothesis, not a confirmed animation
  fix. No automated input, new hook or viewmodel traversal was added from it.

## Missing evidence and acceptance conditions

| Unresolved unit | Evidence needed to resolve it | Current status |
| --- | --- | --- |
| Installed-client identity | Matching game version, PE identity and module hash from an authorized capture | `missing` |
| Engine ABI and thread affinity | Matching binary/symbol or call-site evidence; a unique pattern is insufficient | `missing` |
| HUD selection icon | User observation for the current candidate, separate from held geometry | `missing` |
| Held-model and animation state | User observation of deploy, slash and inspect for the current candidate | `missing` |
| Recreated-item behavior | Observations across weapon switch, respawn and round transition | `missing` |
| Resource readiness | A supported completion observation rather than an arbitrary delay | `missing` |
| Necessity of extra identity or paint writes | Evidence specific to the requested original finish | `missing` |
| Referenced research provenance | Actual source snapshots or retrievable immutable primary-source references | `missing` |

No additional fields, hook addresses, executable patches or alternate calling
mechanisms were introduced from the report. Source/build completion and local
test success remain separate from target acceptance. Protection response is
`not exercised`.

## Current checkpoint

observed: the current Release build completed with exit 0. The targeted
`skin_patch` and `knife_model` checks passed, followed by all nine registered
CTest checks. Exact commands, artifact hashes and the distinction between the
built and previously installed executable are in
[Recorded verification](butterfly.md#recorded-verification).

observed: the earlier user capture shows changed knife geometry and a stock
HUD silhouette; stock animations are user-reported. Current candidate runtime
observation is `not run`. Full knife replacement remains `partial`.

The next unresolved milestone is evidence about the current candidate's HUD
and animation behavior. This record supplies no new authorization to launch,
attach to or modify CS2 during development.
