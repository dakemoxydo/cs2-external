# Stock knife subclass recognition

Recorded on 2026-12-12.

observed: the user-supplied capture
`codex-clipboard-2dcc0fdb-fcea-4cee-8740-5e490b1eab5d.png` reports
`Unrecognized knife subclass 609768950 for definition 59`.
The capture does not identify the client binary or its version.

derived: `609768950` is MurmurHash2 of `weapon_knife_t` with the existing
string-token seed `0x31415926`. The previous recognition table accepted only the
numeric `59` token, `1058568214`, for that definition. This caused an otherwise
recognized holstered T knife to pause before dispatching its model operation.
Hash calculation follows the [original MurmurHash2 implementation](https://raw.githubusercontent.com/aappleby/smhasher/master/src/MurmurHash2.cpp).
The seed was already documented in this project's `knife_inventory.h` and
the historical forum snapshot retained in Git at `b1eebfb`; no new schema offset or native binding was inferred.

| Symbol | Kind / width | Value | Hash input | Provenance and verification |
| --- | --- | --- | --- | --- |
| `kDefaultCtKnifeSubclass` | uint32 token | `294910436` | `42` | Existing numeric token; independently recalculated. |
| `kDefaultTKnifeSubclass` | uint32 token | `1058568214` | `59` | Existing numeric token; independently recalculated. |
| `kDefaultCtKnifeClassToken` | uint32 token | `2923023425` | `weapon_knife` | Derived classname counterpart; synthetic regression passed, no CT live capture supplied. |
| `kDefaultTKnifeClassToken` | uint32 token | `609768950` | `weapon_knife_t` | Matches the observed definition-59 failure exactly; acquisition and local program regression passed. |
| `kButterflySubclass` | uint32 token | `1353709123` | `515` | Existing destination token, unchanged; independently recalculated. |

The values are hash keys, not addresses or byte offsets. They are independent
of ASLR. Their meaning in a particular client still depends on the runtime
profile and captured entity state; this fix does not establish a new supported
client version.

`src/features/skins/knife_inventory.h` now recognizes the numeric and classname
forms for each stock definition. Opposite-team stock token/definition pairs and
unknown tokens still fail. Definition 515 can retain either recognized stock
form after an earlier model-only attempt, so the existing repair path accepts
both forms. The Butterfly destination token remains unchanged.

All existing guards still compare the exact captured token, handle serial,
inventory slot, entity pointer, ownership and equipment state before use.
Recognizing an alternate token does not allow it to change between capture and
the operation. The native call program, call order, dispatch mechanism,
build-specific bindings, offsets and Chams source were not edited.

## Verification

Working directory: `C:\Users\dakem\Documents\VibeCodeProjects\cs2overlay`.

The regression inserts the literal observed pair `(59, 609768950)` into the
existing synthetic inventory. Before the fix, the following check failed with
`Observed T knife classname token rejected`:

```powershell
cmake --build build --config Release --target cs2overlay_knife_model_tests --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release -R '^cs2overlay.knife_model$' --output-on-failure
```

After the fix:

```powershell
cmake --build build --config Release --target cs2overlay cs2overlay_knife_model_tests --parallel 1 -- /nodeReuse:false
ctest --test-dir build -C Release --output-on-failure --no-tests=error
cmake --install build --config Release --prefix build/Release
```

- Build — **passed**, Release x64. A test-fixture `std::array` deduction error
  encountered during implementation was corrected using an explicit aggregate
  case type; the final test build has no added warnings.
- Behavioral run — **passed**, all 16 CTest checks, 13.52 seconds total.
- Expanded knife test — **passed**: observed T token, derived CT token,
  mismatched/unknown tokens, changed token after acquisition, and execution of
  the existing guarded model program against local fake objects for both stock
  classname forms and the earlier definition-515 repair case.
- Packaging — **passed**, installed executable matches the built executable:
  SHA-256 `49C6319CBFDBEA06C9E3EE6F8B05F0EB62D70D47411EA41A82F6F47EE493AF3E`.
- Chams preservation — **passed**, six hashes match the earlier baseline.
- Agent-operated live game attach and post-fix acceptance — **not run**.
  The original error screenshot establishes the failure. A later user-run
  confirmation is recorded below and is separate from the local tests.

## User-run confirmation

observed: on 2026-12-12 the user supplied capture
`codex-clipboard-3334c8bb-18b2-415d-bcdb-8d3f6a09401b.png`, showing the normal
main-thread model/subclass completion status, and reported that the knife
changed and worked. User-operated model replacement — **passed** for that
session. The captured status is informational and does not request another
attempt; `Check deploy and inspect` is an animation-check reminder.

The screenshot does not show the running executable hash, client version,
HUD icon or animation motion. Per-case HUD/animation, weapon-finish and
lifecycle checks remain **not run**. See the
[current acceptance record](skins-main-thread-2000952.md#user-run-result-on-2026-12-12).

Restart the overlay through `build/Release/GenesisLauncher.exe`, hold a gun,
and enable Butterfly again. If a paused status remains, use `Retry model update`.
The installed launcher/overlay pair is the deliverable; development did not
start or modify a running CS2 process. The later game check was user-operated.
