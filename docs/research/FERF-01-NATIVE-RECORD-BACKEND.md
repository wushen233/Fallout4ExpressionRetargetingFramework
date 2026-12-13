# FERF-01 — Native Record Backend Feasibility

> FERF-02 update: the reset/commit contract and offline oracle have closed the
> G1–G3 gates. See `FERF-02-ACCEPTANCE.md`.

## Proposal

Capture native expression weights, evaluate the FERF retargeting graph, resolve
resource-local MorphRecords, merge them with the native batch, and submit the
combined record arrays to the native Geometry Evaluator.

The intended submission point is the existing dispatcher CALL, after the
engine's dynamic-vertex reset. Calling the evaluator a second time from an F4SE
task is explicitly not the proposal.

## Static evidence in favour

- The Geometry Evaluator consumes record pointers, not native 8-bit indices.
- Primary and secondary accessors expose the record arrays and strides.
- ApplyMorphs and NamedApply already converge on the same evaluator.
- The 54-channel catalog and its mapping table are stable across both runtimes.

This means FERF does not necessarily need to enlarge the native 54-channel
arrays, patch the 176-name cap, rewrite the 8-bit index path, or write FP16
vertices itself.

## Blocking evidence

1. **The evaluator is additive, not absolute.** It reads the current dynamic
   buffer and writes the weighted delta back. Weight 0 does not restore neutral.
   Repeated direct calls accumulate. See `FERF-01-STABLE-BASIS.md`.
2. **No external reset was located.** The native pipeline must reset the
   dynamic buffer somewhere, but FERF-01 did not identify or prove that point.
3. **Auxiliary-record semantics are unproven.**
4. **Record ownership and lifetime are unproven.**
5. **Thread affinity and lock scope are unproven.**
6. **Render-commit timing is unproven.**

## Verdict

**NO-GO for direct per-frame absolute-weight use. CONDITIONAL GO only for an
offline POC that first proves a stable basis reset or a correct delta-tracking
scheme.**

The viable shape is **dispatcher argument injection**: replace or extend the
record batch at the existing ApplyMorphs CALL so it is evaluated once in the
engine's normal update. This preserves engine-owned timing and avoids an extra
additive pass. It still requires proof that:

- the dynamic buffer is reset from a stable basis before the CALL;
- the CALL happens once per visible update, not multiple times;
- the native batch capacity can be extended without colliding with the engine's
  54-channel arrays;
- FERF records are not applied again by another path.

The next stage must first locate the native reset point, then run a controlled
Unicorn/NumPy oracle that proves:

- a stable basis can be supplied or restored;
- repeated evaluation at the same weight does not drift;
- neutral 0 → 1 → 0 returns to the input basis;
- the auxiliary array may be null for the tested record types;
- the count and vertex-domain checks can be enforced before the call.

If the reset point cannot be proven, fall back to an explicit basis-restoration
design or to Virtual Morph rather than forcing direct Native Record calls.

## Legacy warning

HeadMorphExtensionPOC's AE path recomputes `FOD.vertexData + delta * weight` and
writes the dynamic vertex buffer after every matching dispatch. It therefore
likely overwrites native FaceGen output rather than adding to it, and it does
not update normals/tangents. That is evidence for what not to do: FERF's
Native Record route must submit a combined native+proxy batch through the
native evaluator, not write a second geometry result behind the engine's back.
