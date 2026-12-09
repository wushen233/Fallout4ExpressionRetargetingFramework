# FERF-01 — Native Record Backend Feasibility

## Proposal

Capture native expression weights, evaluate the FERF retargeting graph, resolve
resource-local MorphRecords, merge them with the native batch, and submit the
combined record arrays to the native Geometry Evaluator.

## Static evidence in favour

- The Geometry Evaluator consumes record pointers, not native 8-bit indices.
- Primary and secondary accessors expose the record arrays and strides.
- ApplyMorphs and NamedApply already converge on the same evaluator.
- The 54-channel catalog and its mapping table are stable across both runtimes.

This means FERF does not necessarily need to enlarge the native 54-channel
arrays, patch the 176-name cap, rewrite the 8-bit index path, or write FP16
vertices itself.

## Blocking evidence

1. **Stable basis is unproven.** The evaluator reads the dynamic buffer.
2. **Auxiliary-record semantics are unproven.**
3. **Record ownership and lifetime are unproven.**
4. **Thread affinity and lock scope are unproven.**
5. **Render-commit timing is unproven.**

## Verdict

**CONDITIONAL GO for FERF-02 offline POC. NO-GO for runtime production use in
FERF-01.**

The next stage must run a controlled Unicorn/NumPy oracle that proves:

- a stable basis can be supplied or restored;
- repeated evaluation at the same weight does not drift;
- neutral 0 → 1 → 0 returns to the input basis;
- the auxiliary array may be null for the tested record types;
- the count and vertex-domain checks can be enforced before the call.

If any of these fails, fall back to Native Named or Virtual Morph rather than
forcing the Native Record path.

## Legacy warning

HeadMorphExtensionPOC's AE path recomputes `FOD.vertexData + delta * weight` and
writes the dynamic vertex buffer after every matching dispatch. It therefore
likely overwrites native FaceGen output rather than adding to it, and it does
not update normals/tangents. That is evidence for what not to do: FERF's
Native Record route must submit a combined native+proxy batch through the
native evaluator, not write a second geometry result behind the engine's back.
