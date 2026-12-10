# FERF Status

## Current stage

FERF-02 — Native reset contract and record-batch injection validation.

FERF-03A builds on the [accepted OG observer install and execution](https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/pull/3#issuecomment-7589370451).
G5-L2 remains PARTIAL for 0.2.3. FERF 0.2.4 adds short whole-scope capture,
synchronous native argument snapshots and strict witness analysis. The 0.2.4
live result is pending. See [FERF-03A evidence and experiment](FERF-03A.md).

## Repository

- Public: `https://github.com/wushen233/Fallout4ExpressionRetargetingFramework`
- Default branch: `main`
- Development branch: `feature/ferf-02-native-record-poc`
- Local path: `E:/Workspaces/FO4/projects/Fallout4ExpressionRetargetingFramework`
- FERF-01 Draft PR: `https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/pull/1`
- FERF-02 Draft PR: `https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/pull/3`
- Stack: `https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/stack/4`
- CI: `.github/workflows/ci.yml`, green at the last verified HEAD

The current handoff commit is the exact PR head for the 0.2.4 candidate.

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
- FERF-02 reset chain verified on OG, installed AE, and AE local copy.
- Reset/commit/evaluator oracle: 72/72 cases and 318/318 checks pass across three images.
- Zero native records skip the inner Geometry Evaluator.
- Auxiliary selection for resolved channels preserved in the tested case.
- Resource-local `MorphCatalog` and `BatchPlanner` implemented.
- Default-off reset/commit/batch observers, Win32 CALL transaction installer,
  bounded trace ring, CSV export, and Python trace analyzer added.
- OG loader load-only check passed on 0.2.1.

## Current research focus

- Runtime resource ownership and Geometry Identity under a live process.
- Full auxiliary null/unresolved alignment contract.
- Read-only in-game diagnostic validation.
- Shared dispatch bridge design with TRIEMF.

## Blockers

1. The reset point is located and offline-verified, but live scheduler, lock,
   resource ownership, and generation identity remain unproven.
2. No local Address Library database was available; assembly-level RVAs are
   verified, Address Library IDs are UNKNOWN.
3. G5-L1/L2 runtime validation of the observer hooks has not been performed.
4. The installed AE image is `fdcef37…`; the FERF-01 local copy is
   `061c1ab3…`. Both are 1.11.240 and pass the same offline cases.

## Verified facts

- OG `de0d932…`, installed AE `fdcef37…`, local AE copy `061c1ab3…`.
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
- Reset before evaluation returns the dynamic buffer to a nonzero base.
- No-reset sequence accumulates; reset after accumulation restores the base.
- Early-return reset leaves the dynamic buffer unchanged.
- Native ApplyMorphs with zero resolved records skips the inner evaluator.
- The synthetic Win32 installer test covers success, target conflict, page
  protection restoration, and restore.

## Unverified assumptions

- speech/emotion producers and blend order;
- all head parts use the documented dispatcher;
- auxiliary records may be null in mixed batches;
- native geometry commit timing;
- NamedApply per-frame safety;
- diagnostic hook runtime safety.

## Next stage

FERF-03 starts only after G4/G5 diagnostic and resource-identity validation.
No production retargeting claim is made before that gate.
