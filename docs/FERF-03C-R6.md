# FERF-03C-R6 — locked native numerical shadow, ownership still open

R5 baseline 40941884: 108 four-phase chain matches, 104 complete-scope
candidates, successful same-process reload invalidation, declared HDPT
unique. Resource refcount sampled 1, no FERF-owned lifetime lease.

## Actual OG binary evidence

Owner OG image SHA256 de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1.
Resolver 687D80 temporary acquisition via 67EBD0; at 687DCC lock dec
MorphData+8, on zero calls vtable+8, then RTTI and returns borrowed pointer.
67EBEF holder+18 CMPXCHG, 67EC57 lock inc MorphData+8, 67EC7D releases
holder. Neither this temporary ref nor sampled refcount constitutes a
FERF lease. Attach/detach writer and whole-program lock ordering unresolved.
No attempt to acquire holder lock inside geometry lock or resurrect a ref.

Evaluator 682311 obtains geometry+178 lock via 1BC3460; 682366 decodes
packed source to float32 temporary; 68245C calls DIFF apply 682A90; then
68251E FeatureCommit or 682528 NormalCommit, then 682530 releases outer
geometry lock via 1BC3490. The two commit CALLs are new transactional
observers with exact target checks and forwarding once. They observe
inside this specific native outer geometry lock, not general ownership.
CET prologue wrapper is separately recognized; no claim CET numeric pass
until actual data. Full executor-body/DIFF/decode/constants fingerprints
before patch: 6822C8/2A5 EF101CF35EDB3D50; 682A90/4C0 EE935A01F26A0B6A;
6945C0/9E AB37703439D19493; 2CEAEA0/40 2DDA9C89E5E79E2D.
OG decoder exponent31 is finite, not IEEE Inf/NaN. DIFF applies signed
16-bit components, weight*scale first, then component multiply, then
float addition, in original record order; four-vertex signed runs and
packed tail validated. Runtime calculations use FERF-owned bounded scratch
with separate rounded float operations; only full-domain primary DIFF,
all-null aux, matching decode and chain anchors, finite data, nearest rounding.

## Numerical observation

Decode exit: independently decode all reset packed XYZ, compare actual
float32 temporary bits, snapshot native record payloads by bounded RPM,
check header stability, independently accumulate native result and then
hypothetical appended proxy (proxy payload must match local asset again).
Commit entry: compare native temporary bitwise, hash expected/actual and
hypothetical merged float arrays. Commit return while outer lock still held:
compare every packed XYZ component against PackOgBasis; same buffer,
vertex count, stride and epoch required. No game memory writes, no extra
Evaluator call, no proxy execution; hypothetical hashes only. Runtime
float and packed mismatch counts exported in site23 and 24 under evaluator;
Analyzer validates complete scope, association and matching decode.
Current candidate gate additionally requires one commit and both numerical
matches; numericAttempts/PASSED process counters. Zero native remains
ineligible. Mask 1FFFF for full R6 configuration (17 actual call sites).
Actual native output match is bounded evidence for existing prefix and
backend, not validation of appended proxy execution or retained lifetime.
Raw arrays not exported. Actual loaded provenance/HDPT, detach, native
generation, resource lease and common synchronization for future injection
remain HOLD. All write and qualified flags stay false.

Unit checks cover custom half decode, signed run/skip/tail, zero, no-reset
accumulation, reset no-drift, malformed run/extent and trace adversarial
association/mismatch. Test same OG/CET/INI/TRI and save twice or three
times after installing verified package; no need to repeat reload this
round. If native mismatch, preserve evidence and investigate; no tolerance
relaxation.
