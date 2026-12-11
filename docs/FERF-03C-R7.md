# FERF-03C-R7 — owned delta, locked commit comparison

R6R1 live: 87 complete exact native Float32 and packed witnesses, one
positive candidate with both hypothetical merged hashes, process 90/90
native exact. R7 does not change any engine parameter or vertex bytes.

Owner OG executable SHA256 de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1.
Additional regions FNV1a64: 244D0/7B 55EB33FE5675B20D; 1BC3540/FC
504F1EF31F34F5F5; 1BC3650/1C3 DBBD71CC8C073599; 1BB1620/18
E01523B8097DDF89. Recomputed directly from PE section offsets.
Native evaluator call sites 68251E/682528 pass final flag zero. Existing
outer geometry lock uses owner at +178 and recursion count +17C, dynamic
buffer +180. Normal and feature commit consume XYZ synchronously in
the examined flag-zero path; auxiliary preserved.

Offline isolated Linux x86-64 ms_abi harness using the supplied OG
image regions (no game code included in repository): 90 DIFF cases,
129150 float comparisons, 270 paired commit cases, all exact. Tested
1/3/4/9/512/2341 vertices, 5 weights and 3 delta distributions, normal,
feature and feature with auxiliary copy. Native recursion and packed
writer executed; GetCurrentThreadId, unexpected-wait abort and memcpy_s
provided by harness. Source and auxiliary unchanged, guard bytes and
lock metadata intact. Not a full-engine test or a resource lifetime proof.

At existing evaluator commit entry (no added hooks) after exact native
float comparison, copy actual native snapshot into separate FERF scratch,
apply immutable owned compacted TRI payload, compare each Float32 and
packed component against prior borrowed-record shadow. Reject overlap,
nonfinite source/expected, invalid size/weight and arithmetic failures.
Current gate requires positive proxy, topology, flag zero, same dynamic
domain/epoch, native lock owner current thread and nonzero depth.
After forwarding the ORIGINAL commit parameters once, require matching
lock owner/depth and domain, exact original packed output and late/early
merged hash match. Never substitute the owned pointer. Prepared without
post observation is ContextChanged; repeated commit invalidates.
No change to R6R1 candidate semantics; ownedCommitReady is a stricter
separate counter, not a write qualification. Existing target/resource/
borrowed record provenance gates still in force; the late calculation
itself does not read borrowed proxy data.

Site26 OwnedCommit sibling of NumericSummary and Plan: shape=lock owner,
geometry=original temporary, base=owned float hash, resourceArgument=
owned packed hash, auxiliary high32 changed packed/low32 changed float,
node high32 before/low32 after depth, count=components; flag low6 status,
bit6 feature route, bit7 owned-ready reported. Analyzer cross-checks
strict scope, paired fields, numeric summary, actual temporary, hashes,
thread, lock depth and candidate. No proxy execution or qualification.
Omitted/zero no owned attempt. Retain Hook mask 1FFFF and write hard false.

Owner test after build acceptance: use existing OG/CET/TRI experiment;
recommend RUprLidDn only for controlled positive-path capture if Channel18
remains absent. Need positive-weight evidence and changed packed components.
Actual resource attachment, engine-wide lock ordering, AE, and first
substituted commit remain open. No general native lease inferred.
