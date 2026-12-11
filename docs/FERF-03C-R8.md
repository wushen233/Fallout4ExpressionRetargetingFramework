# FERF-03C-R8 — one-shot controlled application

R7 live accepted 87/87 owned exact, 85 complete ready, 88/90 cumulative.
Feature route, lock depth 1->1, source RUprLidDn channel41 (~0.03), 1520
changed packed components. Current R8 is NOT general write qualification.

## Experimental opt-in and boundaries

Default and shadow INIs keep both EnableRetargetWrite=0 and
EnableControlledCommitExperiment=0. For a disposable isolated OG test,
explicitly enable both and keep source RUprLidDn, actor 0x14, Shinano_Head,
the same SHA256-pinned Head.tri and FERF_Test_Mouth_Open; CET VerifiedCET
only, no TRIEMF, RequireResetEachUpdate=1 and MinimumStableUpdates>=3.
One substitution per process, in an active capture, Feature Commit flag0
only, weight positive <=0.05, no clamping or synthetic input, changed
packed components required. No write on omitted/zero/unsupported path.
General writeEligible and qualifiedShadowPlans remain false/0; new
controlledCommitArmed indicates this specific experiment only.

R8 gate requires exact current native Float32 and prior owned shadow,
complete prefix/aux/reset/decode, current lock owner/depth1, dynamic
domain, epoch, backend, declared unique part, current resource chain
and record anchor, fresh exact topology, same prior completed Ready
binding token and thread. Original input and owned scratch are rechecked
immediately before budget consumption. Precommit gate does NOT use current
EndDispatch as authorization. Process budget consumed before forwarding.
Use only FERF-owned XYZ, keep geometry/aux/flag, forward original
FeatureCommit once. No second evaluator or commit, no native record
insertion or direct engine memory writes. No additional hook sites.

Compare actual packed output against all owned XYZ components and
expected hash before outer unlock, recheck lock/domain. Report native
Float32 exact separately; native packed result is SUBSTITUTED_EXACT
(status11), not native equality. EndDispatch confirms context and marks
application passed or sticky failure. Next complete same-binding native
reset/decode/commit with exact native output is recovery evidence; no
further substitution in this process. Reload interrupts pending session,
never rearms budget. Missing/failed evidence is not recovery. Failure
does not roll back a completed commit; subsequent calls use original
parameters. Restart to run another test; no production usage.

Site27 ControlledCommit sibling of Plan: flag low7 result (0 none,
1 ineligible,2 warmup,3 budget used,4 selected,5 applied exact,6 failed,
7 recovery exact,8 recovery failed), bit7 substitution selected;
shape=applied mismatch count, geometry=original temp, base expected
owned packed hash, resourceArgument=actual packed hash, auxiliary=weight
bits, node=FaceNode, count=components. Analyzer associates complete
numeric and owned witnesses, distinguishes actual application from shadow.
Manifest controlledState 0 idle/1 selected/2 applied/3 recovered/4 failed/
5 interrupted, controlledPassed/Failed and recoveryPassed/Failed.
MergedExecutions counts selected forwards, not verified outcomes.
Actual runtime, full ownership, AE and continuous write remain unqualified.

Test on copy of original save; exit without keeping experimental saves.
Capture 2-3 saves as before. Expect one selected and verified commit,
then native recovery; no second substitution. If any error, restore 0.3.8
or disable both opt-ins and restart. This one-shot is for numeric evidence,
not intended to remain visibly active.
