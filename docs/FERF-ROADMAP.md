# FERF Roadmap

## FERF-01 — Foundation and dual-runtime research

Repository, audits, binary identity, 54-channel catalog, dispatcher ABI,
MorphRecord ABI, index domain, offline harness foundation, fail-closed
diagnostic plugin, architecture, CI.

Exit gate: stable-basis contract identified; reference audits complete; Draft PR
reviewable.

## FERF-02 — Native Record Backend POC

- Reset point located and offline-verified on OG and both AE copies.
- Prefer dispatcher argument injection over an extra evaluator call.
- Unicorn oracle for reset, commit, DIFF evaluator, and native ApplyMorphs.
- Resource-local MorphRecord resolver and BatchPlanner implemented.
- Native record batch with primary/secondary strides.
- Auxiliary-record semantics partially characterized.
- OG/AE offline numerical equivalence.

Exit gate: live resource identity, ownership, and read-only diagnostic
validation, or the route is rejected with evidence.

## FERF-03 — Native Expression Capture

- Runtime dispatcher capture in an isolated profile.
- Actor / geometry / HeadPart identity.
- Speech, emotion, blink, and look observation.
- Batch vs single update paths.
- Save/load and actor unload lifecycle.

## FERF-04 — First native expression retarget

Prove a non-native test morph (`FERF_Test_Mouth_Open`) follows an native
`JawOpen` dialogue weight, returns to neutral, preserves sculpt data, and leaves
native expression state intact.

## FERF-05 — Advanced graph

Many-to-many, curves, corrective mappings, additive/replace modes, multiple head
parts, profile registry.

## FERF-06 — Compatibility and lifecycle

TRIEMF, HeadMorphLimit, ARDEP, LooksMenu, multi-actor, save/load, rebuild,
shared dispatch bridge, external API.

## FERF-07 — Asset toolchain

Blender/VRoid/VRM/ARKit/MMD profile generation, TRI validation, vertex-domain
checks, mapping editor.

## FERF-08 — Optimization and release

Sparse deltas, caching, record batching, multi-actor budgets, OG/AE runtime
acceptance, packaging, documentation, release.
