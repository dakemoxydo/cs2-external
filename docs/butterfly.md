# Butterfly Knife reference implementation

Current source: [client-2000952 main-thread integration](skins-main-thread-2000952.md).
The source now queues native material and model/subclass operations through SDL.
The sections below preserve earlier implementation checkpoints. Their direct
worker-thread calling mode, missing-refresh statements and hashes are historical.
On 2026-12-12 the user confirmed that the knife changed and worked after the
[stock-token fix](knife-subclass-tokens.md). See the
[current user-run acceptance record](skins-main-thread-2000952.md#user-run-result-on-2026-12-12)
for the status screenshot and the unreported HUD/animation/material cases.

The [installed-client inspection](skins-2000952.md) describes the superseded
archive signatures and material patch. Statements below about worker-thread
dispatch, missing native refresh, older test counts and unmatched bindings
belong to those earlier checkpoints. The current source uses SDL scheduling
and the native subclass/HUD notification described in the current record.

## Scope and evidence

The requested feature is the original-finish Butterfly Knife, selected from
`Skins` in the left sidebar, without a 3D preview. Source authoring, builds,
local tests and workspace packaging are in scope. Opening, attaching to or
modifying CS2 during development is excluded by the user's instruction.

observed: the user supplied `FemboyChanger-1.2_[unknowncheats.me]_.zip` with
SHA-256 `D46A4E8CC955297886EFFB2F26BD38836988AA1D702A23D8CA2C5597AD361297`.
It contains C# source, including `Core/ModelSwap.cs`, `Core/SkinChanger.cs`,
`Core/Memory.cs`, and `Core/Offsets.cs`. Source files were extracted for static
inspection into `build/reference/femboychanger-D46A4E8CC955/`; none were run.
There is no license file in this supplied archive. The project implements its
own bounded integration around the observed calling contract.

The screenshot describes an update to game version 14172. A comment in
`Core/SkinChanger.cs` refers to a July 22, 2026 client build. Neither establishes
the identity of the user's installed `client.dll`.

## Contract provenance

| Value or operation | Kind | Source in supplied archive | Status |
| --- | --- | --- | --- |
| Butterfly item definition 515 | Item schema identifier | User references; independent item data inspected during research | Candidate for installed game |
| Entity chunk header +0x10, identity stride 0x70 | Runtime layout | `Core/SkinChanger.cs`, entity-list constants and `EntityFromHandle` | Matches existing project constants; not validated against installed game |
| Identity handle +0x10 | Runtime layout | `Core/SkinChanger.cs`, `IdentityHandleOffset` | Full index and serial checked on every acquisition |
| Item view = weapon + AttributeManager + Item | Embedded schema layout | `Core/Offsets.cs`; `Core/ModelSwap.cs` | Field offsets acquired from the project's loaded schema |
| GetStaticData vtable slot 16 | Virtual call slot | `Core/ModelSwap.cs`, `GetStaticDataVIndex` | Source-backed; build-sensitive and unverified in CS2 |
| Definition model-path vtable slot 7 | Virtual call slot | `Core/ModelSwap.cs`, `GetModelPathVIndex` | Source-backed; build-sensitive and unverified in CS2 |
| SetModel x64 byte pattern | Function identity candidate | `Core/ModelSwap.cs`, `SetModelSig` | Must uniquely match executable code at an x64 unwind-function boundary |
| Inventory vector: count at +0, elements at +8 | Runtime container layout | `Core/SkinChanger.cs`, `ApplyWeapons` | Count bounded to 64; failed reads invalidate acquisition |

The pasted article describes a different implementation with UpdateSubClass
and animation hooks. Those functions/hooks are absent from this ZIP.
The current source additionally contains a candidate subclass update, derived
from an independently inspected public implementation; it contains no animation
hook. The implementations must not be treated as identical.

observed: on 2026-12-11, the independently read
[X0reca implementation](https://raw.githubusercontent.com/X0reca/cs2-internal/main/Internal/skin/skin_changer.cpp)
provided candidate subclass metadata and a function contract in `kKnives`,
`UpdateSubclassFn`, and `ResolvePatterns`. No immutable revision or matching
installed-client ABI was established. This is source provenance, not runtime
compatibility evidence.

Additional user-supplied research, its missing artifacts and contradictions are
preserved in [the research reconciliation](butterfly-research.md).

## Implemented path

Module ownership is described in [Structure.md](../Structure.md#skins).
The public user workflow is in [README.md](../README.md#skins).

1. Enable `Butterfly Knife`. A dedicated handle is opened against the same
   process instance as the existing read attachment, checked by creation time.
   This mode explicitly requests model-call rights; the older parameter-only
   writer keeps its smaller access set.
   The requested rights follow the documented
   [CreateRemoteThread contract](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-createremotethread).
2. Read the local pawn and its weapon services using the acquired schema.
   Resolve owned weapon handles through the entity list with full serial
   equality. Accept default CT/T knives or an existing Butterfly definition.
3. Wait until the knife is holstered and another weapon is active. Recheck
   inventory membership, pawn, entity pointer, full handle, definition and
   recognized subclass state. Unknown subclass combinations pause the operation.
4. Resolve the reference model and candidate subclass bindings only in executable client sections.
   Require exactly one match, a recorded function entry, unchanged PE timestamp
   and image size, and an executable GetStaticData target inside the client.
5. The current source attempts a subclass rebuild as well as a model update.
   It checks item identity and equipment state before and after the subclass
   call. The model path still comes from item data. Calls are asynchronous;
   the UI is not blocked while waiting. No separate HUD refresh, viewmodel
   traversal or animation hook is implemented.
6. Poll the thread, check its exit status and read back the item identity and
   definition and subclass. A returned call is reported as a returned call, not as visual
   proof. Reapplication is bounded to three attempts for the same identity.
   A failed precondition or unresolved call pauses the feature until Retry.

There is no game-thread dispatch mechanism in the supplied reference. This
implementation retains its remote-thread calling mode. Its thread affinity,
vtable contract, resource loading, object-lifetime races and animation behavior
remain unverified on an actual CS2 build. Signature and pointer checks cannot
establish those properties. The mode is explicitly experimental and defaults
to off. It must not be described as a completed, verified animation solution.

## Lifetime and failure behavior

The model program is written into a read/write allocation, changed to
execute/read and flushed before execution. Its page is freed only after the
thread has finished. A five-second timeout does not free running code or start
another call. Disabling stops new work; an in-flight call cannot be cancelled
safely. Its resources are retained for later completion polling.

If the overlay exits while a call is still running, the bounded pending code
page remains in the target until target-process exit. This deliberately avoids
the reference `Memory.CallStub` bug: it frees its allocation after the timed
wait without proving that the thread finished. No remote thread is terminated.
The distinction between a signaled thread and a timeout follows the documented
[WaitForSingleObject results](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-waitforsingleobject).

An engine subclass call can already have changed cached state. A subsequent
failure pauses further work without attempting a definition-only rollback;
restoring one field would not reconstruct that engine state. Faults or unknown
completion also leave model state unknown. Disabling does not reconstruct the
original model; let the game recreate the item, or restart the game if needed.

## User workflow and configuration

The installed launcher is `build/Release/GenesisLauncher.exe`, alongside the
updated overlay executable. Start the overlay, hold a gun, open the left-sidebar
`Skins` page and turn on `Enable Butterfly Knife`. Wait for the returned-call
status before equipping the knife. The mode changes the knife type/model and
does not apply or clear existing paint attributes. No weapon-preview GLB is
used by this operation.

Save or load selections through `Settings > Profiles`.

| Profile key | Setting | Default | Effect |
| --- | --- | --- | --- |
| `skinchanger_butterfly` | `skins.butterflyEnabled` | `false` | Activates the experimental Butterfly model path |
| `skinchanger_enabled` | `skins.enabled` | `false` | Activates the independent weapon-parameter writer |
| `skinchanger_weapon` | `skins.weapon` | `0` | Selects the parameter editor's weapon; does not select a knife model |
| `skinchanger_ak47_*`, `skinchanger_m4a1s_*`, `skinchanger_glock_*` | Per-weapon enabled, paint, wear, seed and StatTrak values | Disabled, paint `0`, wear `0.01`, seed `0`, StatTrak `-1` | Configures fallback values only |

Either enable switch keeps the `Skins` feature active. Loading a profile
initializes its candidate `skins` settings to defaults, so absent keys in older
profiles cannot retain enabled writes from the previous profile. A malformed
profile is rejected before publishing the candidate settings.

`Retry model update` is disabled while Butterfly is off. Both retry controls
use the feature's shared retry signal; if both modes are enabled, that signal
also resets the parameter writer's error state. A pending model call is polled
first and is not replaced by a second call. If all Skins modes are disabled,
completion cleanup can remain deferred until the feature is enabled again or
the overlay shuts down; the target code page remains alive meanwhile.

## Status interpretation

| Status or symptom | Meaning and next check |
| --- | --- |
| `Waiting for CS2` | There is no usable process attachment/client snapshot yet |
| `Join a map to select Butterfly Knife` | The current local pawn or inventory root is absent |
| `Switch to a gun` | The selected knife is active, or no usable other active weapon was observed; holster it first |
| `Required knife inventory schema is missing` | An acquired field is absent or invalid; inspect the offset diagnostics |
| `SetModel signature is missing or ambiguous` | The reference binding cannot be used for this image; retries do not prove compatibility |
| `UpdateSubclass signature is missing or ambiguous` | The candidate subclass binding is unavailable for this image; automatic work is paused |
| `Unrecognized knife subclass` | The observed definition/subclass combination is outside the accepted source-backed set |
| `Model binding or knife identity failed validation` | The captured item or reference function preconditions no longer hold; no new model call is dispatched |
| `Updating the holstered knife model` | One call was dispatched and its completion is being polled |
| `Subclass and model calls returned` | Exit status and identity/definition/subclass readback were accepted; HUD and animation checks are still required |
| `Item state was not reset` | A call failed after state may have changed; the feature does not claim rollback |
| `Model call is still running` | The five-second observation threshold elapsed; memory is retained and another call is not started |
| `The game keeps replacing the knife` | The same identity reached the reapplication ceiling; automatic work is paused |

Errors and reference-binding metadata are written through the project's logger
to `cs2overlay.log` in the process working directory. Launcher-managed sessions
use the executable directory; a directly launched process can use a different
working directory. Initialization truncates the log. Preserve the PE timestamp,
image size, function RVA, exact status and Win32/exit code before restarting
when diagnosing a user-run test.
Those identifiers describe the observed image/call, not a supported-build claim.

## Validation and manual acceptance

From the repository root:

```powershell
cmake --build build --config Release --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
```

`cs2overlay.knife_model` checks synthetic inventory acquisition, stale serials,
held-knife rejection, invalid counts, missing schema and failed reads. It also
executes the generated Win64 model program inside its own test process against
local fake objects: argument passing, virtual calls, return codes, null results
and guard branches. The regression fixture also checks subclass/model ordering,
previously changed definitions with stock subclass state, unknown subclass
rejection and identity/equipment changes during a synthetic rebuild.
It never opens CS2. This is a local ABI test, not game
acceptance, and does not establish safety of calling engine functions from a
remote thread.

`cs2overlay.skins_config` checks actual profile save/load, default-off behavior,
legacy profiles and activation with only Butterfly enabled.

Game launch, attach and target execution were not performed by the development
agent. The user's earlier model-only test is recorded below. For later user testing, record the client
identity and log binding first, then enable the feature while holding a gun.
After the status reports that the model call returned, equip the knife and
check deploy, slash, inspect, weapon switches, death/respawn and round restart.
Record model and animation outcomes separately. A failure at any of these
stages is not resolved by the local ABI test.

## Recorded verification

observed: on 2026-12-11, commands run from the repository root produced the
following results for the current subclass candidate.

| Check or stage | Status | Evidence and scope |
| --- | --- | --- |
| Release x64 build | `passed` | `cmake --build build --config Release --target cs2overlay_knife_model_tests cs2overlay_skin_patch_tests cs2overlay --parallel 1 -- /nodeReuse:false`, exit 0 |
| Local CTest suite | `passed` | Nine of nine checks passed; `build/Testing/Temporary/LastTest.log` records each result |
| Workspace packaging of current subclass candidate | `not run` | The previously installed model-only executable differs from the current build; do not identify it as the new candidate |
| CS2 launch and attach | `not run` | Excluded from development execution by the user's instruction |
| Target model-call execution | `not run` | The ABI fixture runs only in its own local process |
| Current candidate HUD and animations | `not run` | No user result for the subclass candidate has been supplied |

The previous model-only installed EXE's SHA-256 is
`F00A1DB9B1D622B3CDC3122F2FF1AE98BEC8DC08F5E8DB43D1B3848A1DF66DB0`.
The current built EXE's SHA-256 is
`58D25A07FFE449A791B2D266A8E385B068D6BDEABBEEF4F44A15D856DF759580`.
Both files were hashed separately. Rebuilds can change these values.

### Earlier user observation

observed: the user supplied capture
`codex-clipboard-b635f377-a2b0-40f3-a019-856e33b3852b.png` on 2026-12-11.
It shows Butterfly geometry in hand and a stock-knife HUD silhouette. The user
also reported stock-knife animations; a still image cannot establish motion.
This establishes a partial model-only result, not a fully working replacement.

derived: the missing subclass update was a concrete gap in the previous source.
It is a plausible contributor to stale cached data, but its addition alone
does not establish the cause or resolve HUD/viewmodel/animation behavior.
The supplied research explicitly reports that subclass changes can leave
animations incorrect. These remain separate acceptance conditions.

The new checks are `cs2overlay.skin_patch`, `cs2overlay.skins_config`, and
`cs2overlay.knife_model`. The other registered checks cover offsets, Chams pose,
game state, frame presentation, launcher sessions and appearance. None of the
nine checks establishes live CS2 model or animation acceptance.
