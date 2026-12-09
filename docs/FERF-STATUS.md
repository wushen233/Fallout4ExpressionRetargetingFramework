# FERF Status

## Current stage

FERF-01 — Foundation and dual-runtime native expression research.

## Repository

- Public: `https://github.com/wushen233/Fallout4ExpressionRetargetingFramework`
- Default branch: `main`
- Development branch: `feature/ferf-01-foundation`
- Local path: `E:/Workspaces/FO4/projects/Fallout4ExpressionRetargetingFramework`
- Draft PR: `https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/pull/1`
- CI: `.github/workflows/ci.yml`, green at the last verified HEAD

The exact handoff commit is the PR head at the final FERF-01 handoff; verify it
with `git rev-parse HEAD` on the branch.

## Completed

- Public repository, `main`, and feature branch created.
- Minimal C++23/xmake core, unit tests, and GitHub Actions.
- Canonical 54-channel catalog extracted independently from both executables.
- OG/AE function inventory and dispatcher/accessor/record ABI research.
- Morph index domain: 54, 176, 255, primary 0x38, secondary 0x30.
- NamedApply OG/AE difference documented.
- Geometry Evaluator 5-argument ABI and dynamic-buffer access documented.
- Fail-closed diagnostic `FERF.dll` built locally against locked CommonLibF4 and
  VS2022.
- Plugin metadata declares no Address Library usage and lists OG 1.10.163 plus
  AE 1.11.240 as compatible versions.
- Runtime-independent retargeting graph with unit tests.
- HeadMorphLimit synthetic replay: 542/542 records, 551/551 compaction probes,
  12/12 accessor probes, 54/54 representative weights, float32 max error 0.0.
- Compaction contract independently confirmed: strict 0.01 threshold, any of 12
  components keeps a four-vertex group, 1–3 tail vertices retained.
- ARDEP, TRIEMF, and legacy-project audits completed.
- TRIEMF hook/global-state hazards documented: player-only single target,
  non-transactional install, and `ClearFaceEyeMorphs` side effects.
- HME's external morph writes `FOD.vertexData + delta * weight` into the
  dynamic buffer after dispatch, likely overwriting native output and skipping
  normal/tangent updates.
- LMML is body-only and explicitly refuses `BSDynamicTriShape`; it does not
  prove a head morph path.

## Current research focus

- Locate the native dynamic-vertex reset point, or design an explicit stable
  basis restoration/delta-tracking scheme.
- Auxiliary-record semantics in the Geometry Evaluator.
- HeadMorphLimit offline reproduction and its actual hash gate.
- TRIEMF/HeadMorphLimit hook ownership and shared bridge design.

## Blockers

1. The Geometry Evaluator is additive: it reads and rewrites the current
   dynamic buffer. Weight 0 is not neutral and repeated direct calls accumulate.
   The native reset point outside the evaluator has not been located.
2. No local Address Library database was available; assembly-level RVAs are
   verified, Address Library IDs are UNKNOWN.
3. Runtime validation of the diagnostic plugin has not been performed.
4. The historical AE hash `fdcef37…` is not reproducible; local AE identity is
   `061c1ab3…`.

## Verified facts

- OG `de0d932…`, AE `061c1ab3…`.
- 54-channel order is identical on both runtimes.
- Batch wrapper filters weights to `(0, 1]`.
- Batch capacity is 54 indices and 54 weights.
- Batch/single CALL targets match ApplyMorphs.
- NamedApply returns bool and has an FOD/geometry mode branch.
- NamedApply AE inlines the lookup used by the OG hook.
- Primary records stride 0x38; secondary records stride 0x30.
- The OG Geometry Evaluator's normal path is additive, not absolute.
- Direct weight sequence 0 -> 1 -> 0 produced 0 -> 1 -> 1; repeated weight 1
  reached 2 and 3.

## Unverified assumptions

- speech/emotion producers and blend order;
- all head parts use the documented dispatcher;
- auxiliary records may be null in mixed batches;
- native geometry commit timing;
- NamedApply per-frame safety;
- diagnostic hook runtime safety.

## Next stage

FERF-02 starts only after the stable-basis oracle and the reference/hook audit
are reviewable. No production retargeting claim is made before that gate.
