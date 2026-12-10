# FERF-01 — Offline Engine Harness

> FERF-02 update: the dual-runtime reset/evaluator oracle is documented in
> `FERF-02-DUAL-RUNTIME-ORACLE.md`.

## Goal

Execute the real native evaluator machine code in Unicorn with a synthetic
memory fixture, and compare the resulting geometry against an independent NumPy
oracle. This distinguishes a plausible decompiler signature from actual machine
behaviour.

## Inputs

- OG 1.10.163 `de0d932…` and AE 1.11.240 `061c1ab3…`.
- No game executable or game asset is committed.
- Synthetic MorphRecord fixtures and guard/canary buffers.

## Required cases

- native DIFF evaluator at weights 0, 0.375, 0.5, 0.75, 1.0;
- negative and out-of-range weights;
- 0 → 1 → 0 neutral restore;
- repeated evaluation at the same weight;
- multi-morph ordering;
- high records 176, 254, 255, 256, 270;
- same name in different resources;
- vertex-count mismatch and empty records;
- auxiliary present/absent;
- buffer guard integrity;
- OG/AE numerical equivalence.

## Evidence boundary

Unicorn does not prove resource loading, string pools, actor lifetime, thread
safety, hook installation, or render submission. Offline and runtime results
must be reported separately.

## Current state

The HeadMorphLimit reproduction is complete against the available OG image. The
unmodified verifier's historical hash gate was left active and rejected both
available images, so an explicitly new, fully hash-checked manifest was created
for the vendor image `c53500f7…`. The verified code slices are byte-identical
between the two OG images.

Executed results:

| Check | Result |
|---|---:|
| Reference unit tests | 23/23 |
| Additional fallback/resource contract | 26/26 |
| Synthetic head/outline replay | 542/542 |
| Unit-weight float32 oracle | 542/542 |
| Representative weight cases | 54/54 |
| Sequential contributions | 2/2 |
| Compaction / run-count probes | 551/551 |
| Primary/secondary accessor probes | 12/12 |
| Failures | 0 |

The synthetic assets are not the original Chocolat TRI files. The historical
`9a14…` image and Chocolat assets remain unavailable, so the historical 542
result is still labeled **HISTORICAL** even though an independent synthetic 542
run passed.

The full evidence is in `docs/research/FERF-01-HEADMORPHLIMIT-AUDIT.md` and the
ignored `research-local/manifests/headmorphlimit-synthetic-repro.json`.

This does not validate the realtime expression dispatcher, F4SE hook
installation, resource lifetime, or in-game rendering.

## Geometry-basis probe

The OG Geometry Evaluator `0x682290` was also executed in Unicorn on its normal
path. It reads `geometry+0x180`, adds the weighted DIFF, and writes the result
back. Weight 0 is not a neutral reset; repeated weight-1 calls accumulated
`0 -> 1 -> 2 -> 3` in the probe. The native reset point outside the evaluator
was not found. See `FERF-01-STABLE-BASIS.md`.
