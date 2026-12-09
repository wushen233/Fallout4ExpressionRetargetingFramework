# FERF-01 — Geometry Evaluator ABI and Geometry Contract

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

## Critical unresolved question

The evaluator reads the **current dynamic vertex buffer** under a lock. FERF-01
has not proven whether the source is:

- a stable CharGen/FOD basis restored before each evaluation; or
- the previous frame's already-deformed dynamic vertices.

If it is the latter, calling the evaluator every frame with an absolute weight
would accumulate the same delta repeatedly. That would violate the FERF neutral
restore and stable-basis requirements.

Until this is proven by offline execution and then by a bounded runtime probe:

- do not call the Geometry Evaluator every frame;
- do not use it for absolute expression weights in production;
- do not treat NamedApply's FOD branch as a safe animation path.

This is the single most important FERF-01 technical blocker.

## Auxiliary records

`R8` is a parallel array of auxiliary record pointers. FERF-01 has not proven:

- whether it is one-to-one with `records`;
- whether any entry may be null;
- what data type it points to;
- whether it is required for DIFF or only for other record types.

The NamedApply geometry branch explicitly passes `R8 = 0` with `count = 1`,
which proves null is legal for that call shape. It does not prove null is legal
for a mixed batch.
