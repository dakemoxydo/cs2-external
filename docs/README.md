# Documentation

| Document | Responsibility |
| --- | --- |
| [Project README](../README.md) | Build, install and user entry points |
| [Structure](../Structure.md) | Directories and subsystem ownership |
| [Development](DEVELOPMENT.md) | Methods, data contracts, lifecycle and test selection |
| [Current handoff](HANDOFF.md) | Latest delivered state, checks and remaining evidence |
| [Assets](assets.md) | Required resources, physics-map packing and maintenance |
| [Overlay menu](menu-layout.md) | Layout, typography rules, nested settings and animated local preview |
| [Cosmetics](skin-methods.md) | Catalog/workflow, profiles, native methods, gloves and failure handling |
| [Native glove repair](glove-bodygroup-repair-2026-12-12.md) | User-confirmed method, native bodygroups, source anchors, build/rollback and frozen session evidence |
| [Legacy weapon finishes](weapon-legacy-geometry-2026-12-12.md) | Typed geometry metadata, world/HUD bodygroup selection, checks and paired binary/catalog rollback |
| [Exact cosmetic client](skins-main-thread-2000952.md) | Build-specific native bindings and recorded user Butterfly observation |
| [Knife token regression](knife-subclass-tokens.md) | Observed subclass error and recognition repair |
| [Grenades](grenades.md) | Acquisition, map readiness, simulation and held/released lifecycle |
| [Bullet effects](bullet-effects.md) | Tracer styles, contact geometry and muzzle calibration |
| [Eye origin regression](eye-origin-fix.md) | Inherited view offset and semantic aim joints |

Current methods have one owning guide. Superseded Butterfly/research/client
snapshots and the former forum notes are preserved in Git at `b1eebfb`, for
example `git show b1eebfb:docs/butterfly.md`. They are no longer active manuals.
Recorded test counts belong to their own milestone; current results are in the
handoff. Local build/fixture results do not establish live game acceptance.
