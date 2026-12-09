# FERF-01 — Difference Morph Record ABI

Evidence: **VERIFIED_STATIC** for field offsets and strides; **VERIFIED_OFFLINE**
for the compaction threshold, four-vertex grouping, tail handling, and run-count
semantics.

## Primary record (`0x38` stride)

| Offset | Field | Evidence |
|---:|---|---|
| `0x00` | Name handle | Named lookup compares this qword |
| `0x08` | Record type byte | FOD evaluator accepts type `0` |
| `0x10` | Compressed delta data pointer | DIFF evaluator loads qword |
| `0x20` | Data-present flag / length | DIFF evaluator checks non-zero |
| `0x28` | Delta scale | `xmm9 = weight * [record+0x28]` |
| `0x2C` | Packed/base vertex count | Used to compute tail pointer |
| `0x30` | Model vertex count | Compared with geometry vertex count |
| `0x34` | Run count | Compressed run loop bound |

The stride is proven by the primary accessor:

```asm
imul rax, rax, 0x38
add  rax, rcx
```

## Secondary record (`0x30` stride)

The secondary accessor proves a different layout:

```asm
lea rax, [rax + rax*2]
shl rax, 4
add rax, rcx
```

This is `index * 0x30`. Do not apply the primary 0x38 field map to secondary
records without independent verification.

## DIFF evaluator inputs

```text
RCX    = DifferenceMorph*
XMM1   = weight
R8     = destination vertex buffer
R9D    = geometry vertex count
```

The evaluator:

1. multiplies weight by `record+0x28`;
2. rejects the record when `R9D < [record+0x30]`;
3. loads `[record+0x34]` run count;
4. uses `[record+0x10]` as the packed data pointer;
5. advances a tail pointer by `6 * [record+0x2c]` bytes;
6. decodes signed 8-bit run lengths;
7. applies quantized three-component deltas to the destination buffer.

## Compression contract

The actual compactor at OG `0x2935730` was executed in the HeadMorphLimit
Unicorn fixture against the available image. It establishes:

- complete groups of four vertices (`n & ~3`);
- for each group, `abs(int16 component * record.scale)` is evaluated on all 12
  components;
- the group is discarded only when **all 12** model-space values are strictly
  below `0.01` (`0x3C23D70A`);
- a value exactly equal to `0.01` is retained, so the comparison is strict `<`;
- a group is retained when any one component is at or above the threshold;
- the remaining 1–3 tail vertices are copied regardless of the threshold;
- run bytes are signed chunks of at most 127 groups; run count equals the number
  of emitted run bytes.

The static `and r13d, 0xFFFFFFFC` remains the instruction-level confirmation of
four-vertex rounding. The numeric contract is now **VERIFIED_OFFLINE**, not
inferred.

## Geometry vertex layout

The DIFF evaluator advances the destination by `0x30` bytes per skipped vertex
and also uses 12-byte position payloads in the Geometry Evaluator. These are
internal working layouts, not necessarily the final render vertex stride.
