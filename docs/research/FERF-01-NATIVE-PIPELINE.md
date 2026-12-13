# FERF-01 — Native FaceGen Expression Pipeline

> FERF-02 update: reset/commit sites and offline execution are documented in
> `FERF-02-RESET-CONTRACT.md` and `FERF-02-DUAL-RUNTIME-ORACLE.md`.

Evidence: **VERIFIED_STATIC** for the AE batch path and both runtime dispatch
functions; **HISTORICAL / UNKNOWN** where explicitly marked.

## 1. Confirmed batch path

AE `0x6E8920` shows the live chain directly:

```asm
0x6E894D  mov  rax, [rcx + 0x170]        ; BSFaceGenNiNode::faceGenAnimationData
0x6E8954  movss xmm1, [rax + r9*4 + 0x18] ; BSFaceGenAnimationData::finalExpression
0x6E895B  comiss xmm1, xmm2               ; xmm2 = 0.0
0x6E895E  jbe  skip                       ; weight <= 0.0 is skipped
```

The OG wrapper `0x685C80` contains the same structure with `[rbx+0x170]` and
`[animationData + 0x18 + channel*4]`.

This machine-code evidence verifies:

- `BSFaceGenNiNode::faceGenAnimationData` at `0x170`.
- `BSFaceGenAnimationData::finalExpression` at `0x018`.
- The batch wrapper consumes `finalExpression`, not `speechExpression` or
  `emotionExpression`.
- Only weights in `(0.0, 1.0]` enter the batch dispatch. The upper bound is the
  `1.0` constant at OG `0x2C48D60` and AE `0x2929458`.
- Negative and zero weights are filtered before `ApplyMorphs`.

`speechExpression` at `0x0F0` and `emotionExpression` at `0x1C8` agree with
CommonLibF4's declaration, but their independent machine-code producers were
not proven in FERF-01. They remain **HISTORICAL / UNKNOWN**.

## 2. Batch wrapper contract

Both runtimes allocate a `0x1F0` stack frame:

| Item | Location | Capacity |
|---|---|---:|
| Index array | `rsp+0x30` | 54 × `uint32_t` |
| Weight array | `rsp+0x110` | 54 × `float` |
| Channel loop | `0..53` | 54 |

The wrapper builds a compact list of non-zero channels and calls
`ApplyMorphs(morphData, count, indices, weights, geometry)`. It does not pass all
54 channels unconditionally.

## 3. ApplyMorphs

Both `0x683C90` and `0x6E6980`:

- receive `RCX = morphData`, `EDX = count`, `R8 = indices`, `R9 = weights`,
  `[rsp+0x20] = geometry` at entry;
- resolve primary/secondary MorphRecords through the accessors;
- call the native Geometry Evaluator;
- return no value.

The channel-index map is a 54 × 2 byte table inside the head morph data at
`morphData+0x18`. The loop bound is `0x6C` bytes (`54 × 2`) in OG and `0x36`
entries in AE.

## 4. Single wrapper

The single wrapper iterates a head-part list, resolves one target shape, and
calls `ApplyMorphs` with `count = 1`. Its index and weight arrays are
single-element stack slots (`rsp+0x58` / `rsp+0x60` in AE). It is not evidence
that the native count limit is one; it is a deliberately local one-record update.

## 5. Named Apply

`NamedApply(morphData, name, geometry, weight, mode)` returns `bool`.

- OG calls `NamedLookup` at `0x684010`.
- AE inlines the lookup loop at `0x6E6890–0x6E6913`; the standalone
  `0x6E6DB0` lookup still exists but is not reached from this path.
- The fifth argument is a boolean mode. Non-zero selects the FOD Evaluator;
  zero selects the Geometry Evaluator.
- The function creates a temporary `BSFixedString` for the name and compares
  the candidate record's name handle at `record+0x00`.

This is exactly why HeadMorphLimit's OG hook cannot be ported to AE by changing
one RVA.

## 6. Remaining pipeline questions

The following are not proven in FERF-01:

- which code writes `speechExpression` and `emotionExpression`;
- the final blend/order of speech, emotion, blink, and look channels;
- whether every head geometry receives the batch wrapper;
- whether a native path bypasses the known dispatchers;
- face-animation LOD, distance culling, and dirty-state behavior;
- whether the Geometry Evaluator re-bases from a stable CharGen basis.

## 7. Verified geometry caution

The Geometry Evaluator is additive: it reads `geometry+0x180`, adds the weighted
DIFF, and writes back. Weight 0 is not a reset. The native reset point has now
been located in the head-part update loop; see `FERF-02-RESET-CONTRACT.md`.

These are FERF-02/03 questions and must not be guessed from field names.
