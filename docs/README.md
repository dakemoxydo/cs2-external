# Documentation index

Updated from the current workspace on 2026-12-12. Project documents are in English;
user-facing chat follows the repository's Russian communication rule.

## Start here

| Document | Use it for |
| --- | --- |
| [Project README](../README.md) | Prerequisites, build/install, user entry points |
| [Development and methods](DEVELOPMENT.md) | Current ownership, method map, data contracts, change procedure and diagnostics |
| [Current handoff](HANDOFF.md) | Latest accepted requirements, delivered state, recorded checks, missing evidence and next operations |
| [Project structure](../Structure.md) | Directory map and subsystem boundaries |

## Current feature references

| Document | Scope |
| --- | --- |
| [Grenades](grenades.md) | Independent acquisition, map readiness, simulation, held/released lifecycle and tests |
| [Bullet effects](bullet-effects.md) | Five tracer styles, contact geometry, wall FX and muzzle calibration |
| [Eye origin fix](eye-origin-fix.md) | Inherited view offset, feet/eyes failure, semantic aim joints and regression evidence |
| [Skin library](skin-library.md) | Catalog, local images, browser controls and saved loadouts |
| [Cosmetic methods](skin-methods.md) | Native operation ordering, shared SDL queue, identity/lifetime checks and methods |
| [Glove application](glove-application.md) | Embedded glove item, refresh, capture and limitations |

## Evidence and historical records

| Document | Interpretation |
| --- | --- |
| [Functional stability](functional-stability.md) | Earlier stability pass and its specific check results |
| [Butterfly implementation](butterfly.md) | Original implementation/provenance; later records supersede changed details |
| [Butterfly research](butterfly-research.md) | Research notes, not current runtime proof |
| [Knife subclass tokens](knife-subclass-tokens.md) | Stock-token failure, supplied observation and regression |
| [Current-client main-thread record](skins-main-thread-2000952.md) | Exact-client static provenance and bounded user-reported Butterfly result |
| [Earlier client inspection](skins-2000952.md) | Superseded inspection record; do not copy old bindings into current code |

Older test counts belong to the build recorded in that report. They do not
describe the latest test inventory. The latest recorded full run is linked from
[HANDOFF.md](HANDOFF.md). An offline build/test result never establishes live
game alignment, protection behavior or server acceptance.
