# FERF-01 — Backend Route Comparison

| Route | Mechanism | Advantages | Blockers | FERF-01 decision |
|---|---|---|---|---|
| A. Native Record | Resource-local MorphRecord batch → Geometry Evaluator | Native math, no vertex format ownership, supports custom records | Stable basis, aux records, ownership, thread/commit | **Conditional GO** for offline POC |
| B. Native Named | NamedApply by resource-local name | Simpler lookup, CharGen-compatible | FOD branch may mutate persistent data; inlined AE lookup; unknown per-frame safety | **Conditional / research** |
| C. Virtual Morph | Precompose custom deltas into a private MorphData | Native weight consumption, efficient for linear maps | FMD clone, slot binding, cache ownership, non-linear/corrective limits | **Research** |
| D. Extended Geometry | Own delta math and FP16 vertex writes | Maximum control, ARDEP/LooksMenu precedent | Basis protection, drift, normals/tangents, native overwrite, lifecycle | **Last resort** |

## Why not start with D

ARDEP proves raw vertex access is possible, but its `LiveFaceMorph::Set` is a
binary switch with duplicate-delta assumptions and writes both FOD base and
dynamic vertices. That is not a safe continuous expression engine. D should be
used only if A/B/C cannot satisfy the use case.

## Why not assume A succeeds

The evaluator's source-buffer semantics are not yet proven. A "native-looking"
ABI is not a geometry contract. FERF-01 deliberately stops before claiming
runtime success.

## TRIEMF lesson

TRIEMF proves that replacing the two ApplyMorphs CALL sites is technically
possible, but its global target/material/state model is player-only and not
fail-closed when an actor is blocked. FERF must keep per-actor and
resource-local identity from the start; a global pointer is not an acceptable
shortcut.
