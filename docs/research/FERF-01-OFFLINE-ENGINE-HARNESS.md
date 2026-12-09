# FERF-01 — Offline Engine Harness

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

The harness framework and record ABI tests are present. The full evaluator
oracle is pending the HeadMorphLimit reproduction and is tracked as a FERF-02
entry gate. No Unicorn result is claimed until an actual command output is
stored in `research-local/`.
