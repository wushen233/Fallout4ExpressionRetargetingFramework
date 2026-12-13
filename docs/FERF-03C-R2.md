# FERF-03C-R2 target selection and decode evidence

Source baseline: 7193112078470c16ff245857db7dad5260760456. OG only, existing Shinano overlay and CET route. No proxy writes, no new native hook sites. Version 0.3.2.

- Site 16 (TargetUpdate) reports requested and resolved Actor FormID, Race, current update node, queried GetFaceNodeSkinned node and form token even when equality fails. Flags 1 match, 2 form missing, 3 not an actor reference, 4 null face node, 5 mismatch. This is a pointer correlation, not ownership or HDPT proof.
- Site 17 (TargetPart) is a child of the actual resolver and includes its returned MorphData, shape token, vertex count, up to 24 bytes of name and independent node/name/domain flags. The analyzer requires a complete paired scope and matching resolver.
- A part in the configured asset vertex domain can produce a read-only locked Decode comparison even if actor or shape-name selection fails. This cannot authorize binding or mutation. Basis and decode state are cleared per resolver; decode requires corresponding resolver/dispatch, reset, commit, XYZ mask, known backend and one evaluator entry. Flags 3–14 give explicit unavailable/mismatch reasons; 1 remains exact match. Historical flags 0/2 retain legacy meanings. The analyzer distinguishes attempts, numeric witnesses and identity.
- The original stricter proxy selection remains separate. Merged candidate requires a matching decode and zero-native remains read-only; all qualified counts and write eligibility stay false. Actual HDPT, loaded resource origin, ownership, generation, synchronization across evaluation, integration and live tests remain open.
- Manifest tail is shared by the runtime export and C++ fixture export, avoiding an invalid trailing comma. Python tests parse actual C++-emitted fixture JSON.
- Existing CI builds core and test runner, not the CommonLibF4-dependent plugin; Windows plugin build and live game acceptance are separate.

The explicit domain witness also requires the evaluator parent to belong to a strict reset/batch witness and its geometry/MorphData to agree with the decode metadata. Legacy traces retain their original evidence level. Decode context is cleared at batch return.
