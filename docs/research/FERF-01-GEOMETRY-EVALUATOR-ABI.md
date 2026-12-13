# FERF-01 — Geometry Evaluator ABI and Geometry Contract

> FERF-02 update: the reset/commit point outside the evaluator was located and
> offline-verified. See `FERF-02-RESET-CONTRACT.md`. The additive evaluator
> result below still stands.

## ABI

```cpp
using ApplyGeometryMorphs = void (*)(
    std::uint32_t count,                 // ECX
    const MorphRecord* const* records,   // RDX
    const void* const* auxiliaryRecords, // R8
    const float* weights,                // R9
    RE::BSTriShape* geometry);           // [rsp+0x20]
```

The evaluator rejects null geometry, records, or weights. It is the junction used
by Animation ApplyMorphs and by NamedApply's non-FOD branch.

## Observed implementation

OG `0x682290` / AE `0x6E53F0`:

1. Load `geometry` from the caller's stack and store the other arguments.
2. Acquire a lock through the helper at OG `0x141BC3460` / AE `0x1416E4E80`.
   The helper locks `geometry+0x178` and returns `[geometry+0x180]`, the dynamic
   vertex pointer.
3. Read `BSTriShape::numVertices` at `+0x164` and `vertexDesc` at `+0x150`.
4. Derive the working vertex size from a field of `vertexDesc`.
5. Copy vertices into a temporary buffer.
6. For each MorphRecord, call the DIFF Evaluator (`0x682A90` / `0x6E58A0`)
   with the temporary buffer as destination.
7. Optionally process auxiliary records. The exact auxiliary contract is
   **UNKNOWN**.
8. The evaluator holds the geometry lock while working. Whether the final write
   targets `geometry+0x180` (the dynamic vertex buffer) or another renderer-owned
   buffer is not yet proven. Treat the commit direction as **INFERRED**, not
   verified.

## Verified geometry contract: additive, not absolute

The evaluator reads the **current dynamic vertex buffer** under a lock, copies
it to a temporary buffer, adds `weight * scale * DIFF`, and copies the result
back to the same dynamic buffer. It does not read a separate CharGen/FOD/base
source on the executed normal path.

The OG Unicorn probe executed the real `0x682290`, the dynamic-to-temp decoder
`0x1D27930`, and the temp-to-dynamic commit `0x1BC3540`. With a `+1.0 X` DIFF:

```text
weight 0 -> 0
weight 1 -> 1
weight 0 -> 1
weight 1 -> 2
weight 1 -> 3
```

Starting from `0.5`, one weight-1 call produced `1.5`.

Therefore:

- the evaluator is an **additive delta applicator**, not an absolute-weight
  evaluator;
- weight 0 is an additive no-op, not a neutral reset;
- repeated calls accumulate;
- the result depends on the prior contents of `geometry+0x180`.

This is `VERIFIED_OFFLINE` for OG `0x682290` on the normal path. The AE
evaluator was not executed, but the same structure is present.

## What this means

The native animation pipeline has a reset point outside the evaluator. FERF-01
did not locate it; FERF-02 did. Until the FERF-02 evidence is applied:

- do not call the Geometry Evaluator directly with absolute per-frame weights;
- do not treat NamedApply's non-FOD branch as a safe animation path;
- do not assume the FOD branch provides a stable basis;
- any Native Record backend must either restore `geometry+0x180` from a stable
  basis before evaluation, or submit only a correctly tracked delta.

The preferred architecture is therefore **batch injection at the existing
dispatcher CALL**, not an extra evaluator call. If the engine has already reset
the dynamic buffer before that CALL, FERF can merge its records into the same
once-per-update batch. The additive evaluator is acceptable in that shape; it is
not acceptable as a separately scheduled absolute-weight update.

`docs/research/FERF-01-STABLE-BASIS.md` contains the full probe.

## Auxiliary records

`R8` is a parallel array of auxiliary record pointers. FERF-01 has not proven:

- whether it is one-to-one with `records`;
- whether any entry may be null;
- what data type it points to;
- whether it is required for DIFF or only for other record types.

The NamedApply geometry branch explicitly passes `R8 = 0` with `count = 1`,
which proves null is legal for that call shape. It does not prove null is legal
for a mixed batch.
