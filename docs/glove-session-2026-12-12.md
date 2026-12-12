# Read-only glove baseline: 09:21 session

This is the historical read-only baseline, including its limitations at that
time. The later [native bodygroup repair and user-confirmed result](glove-bodygroup-repair-2026-12-12.md)
supersede the unresolved implementation status below. These baseline snapshots
remain read-only evidence and are not retroactively counted as application tests.

## Artifact and scope

observed: the user supplied the text log for session
`20261212T062153951Z-24540-1`. Its retained archive was inspected directly:
`build/Release/logs/gloves-20261212T062153951Z-24540-1.jsonl`.
SHA-256: `39485aa2a6f3a36bcbbdda90b984d3c0016f233487d4ff597f2c728bdec43077`.

The archive contains 37 valid JSON records with contiguous sequences 1..37,
including 30 snapshots, a completed sampling window and a session-end record.
Snapshots cover 2026-12-12 09:22:18.649 through 09:22:47.851 Europe/Moscow
(06:22:18.649Z through 06:22:47.851Z), a 29.202-second interval.

## Recorded observations

| Field | Observation across all 30 snapshots |
| --- | --- |
| Execution mode | `diagnostics_only: true` |
| Target | PID 23960; creation FILETIME 134415299804934492 |
| Client identity | PE timestamp 1796674819; image size 43606016 bytes |
| Player | Health 100; team 2 |
| First-person actor | `C_CS2HudModelArms`; model capture succeeded |
| First-person model | `agents/models/tm_phoenix/tm_phoenix.vmdl` |
| World-glove actor | `missing`; invalid handle `0xFFFFFFFF` |
| Native/SDK actor results | Equal for both actor categories |
| Embedded glove item | Definition 0; initialized 0; attribute count 0 |
| Requested selection | Definition 5031; paint 1439; seed 0; wear approximately 0.06 |
| Refresh flag | 0 |
| Other cosmetic modes | Knife, paint and agents disabled |
| Snapshot acquisition duration | Minimum 145 us; median 174 us; maximum 222 us |

observed: there are no dispatch/callback/readback events in this archive.
The normal text log explicitly reports cosmetic dispatch disabled. All
snapshots retain the read-only marker. The recorded collection duration is
acquisition time, not complete overlay overhead or game frame time.

## Interpretation and limits

derived: acquisition now reaches the first-person actor and its model. The
earlier generic visual-capture failure must not be interpreted as absence of
the first-person arms in this session. Absence of the separate world-glove
actor does not imply absence of rendered hands.

derived: the selected item remaining unapplied is expected for this diagnostic
build. These snapshots are a baseline, not a failed new application attempt.
The model name alone does not establish an incorrect mesh or material.

The user previously reported progressively slower weapon animations following
repeated Apply. This archive contains no before/after animation timings or
user confirmation of animation speed during the baseline. Target CPU counters
and acquisition durations do not establish animation rate or its cause.
The shared Retry behavior remains a hypothesis, not a demonstrated cause.

| Check or requested item | Status | Evidence or missing unit |
| --- | --- | --- |
| JSONL parsing and sequence continuity | passed | 37 records; sequences 1..37 |
| Runtime observation: read-only actor/model acquisition | passed | Snapshot sequences 6..35 |
| Runtime observation: first-person visual change | not run | Cosmetic application disabled in this session |
| Runtime observation: animation-rate comparison | not run | No matched timing observations |
| Protection response | not exercised | No protection assessment in this session |
| Glove repair | partial | Previously reported visual defect remains unresolved |

No source or binary was changed by the analysis. Only this report and related
handoff/workflow documentation were updated. The game was not started or
attached during analysis, and no screenshots were captured. At the process
check made during analysis, `Get-Process cs2 -ErrorAction SilentlyContinue`
returned no matching process.

## Next discriminating observation

Obtain the user's description of whether weapon animations were normal during
this read-only session. A later performance comparison needs the same weapon,
animation, map conditions and a measured duration on each side. Do not treat
another identical baseline capture as evidence of a repaired visual path or
of a slowdown cause.

## Follow-up: agent independence and 09:29 session

The user asked whether the observed Phoenix model implies an implementation
dependency on that agent, including when a different agent is already equipped.

observed: static review of `src/features/skins/cosmetic_catalog.cpp`,
`src/features/skins/knife_model.cpp`, `src/features/skins/glove_diagnostics.cpp`
and `src/render/menu/tab_skins.cpp` found no literal Phoenix model dependency.
`CosmeticCatalog::Agent` looks up the selected definition and team; the menu
keeps separate T/CT selections. The agent controller obtains its desired model
from that catalog entry. It does not require the existing model to be Phoenix.
The diagnostic reader records the model string without filtering it to Phoenix.

observed: Python inspection of `assets/cosmetics/catalog.json` found 63 agent
entries and 63 distinct model paths: 34 T and 29 CT. There were no duplicate
`(team, definition)` pairs; 59 model paths did not contain `phoenix`. This is
metadata coverage, not runtime compatibility evidence for all agents.

The second inspected archive was
`build/Release/logs/gloves-20261212T062911995Z-26520-1.jsonl`.
It again contains 30 snapshots and a completed sampling window. Its first and
last snapshots identify the same game process instance as the 09:21 baseline,
the same captured Phoenix arms model, `diagnostics_only: true` and
`other_modes.agents: false`. Neither endpoint records an enabled agent change.
The supplied text log also explicitly states cosmetic dispatch disabled.

derived: neither these logs nor the inspected implementation demonstrate the
proposed Phoenix-only defect. No corrective source change is justified by
that hypothesis. This conclusion does not establish support for arbitrary
custom assets or the correctness of an actual runtime model replacement.
Behavioral runs with a non-default equipped agent, a CT agent and custom assets
were not run. The existing glove appearance issue remains unresolved.

Verification scope: static review and offline archive/catalog inspection only.
No application build or native-call test was needed for this documentation
update; no live process access, cosmetic dispatch or graphics capture occurred.
