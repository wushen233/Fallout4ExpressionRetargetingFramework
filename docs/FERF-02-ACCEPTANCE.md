# FERF-02 Acceptance

## Gates

| Gate | Requirement | Status | Evidence |
|---|---|---|---|
| G1 | Dual-runtime Reset static call chain independently verified | **PASS** | `FERF-02-RESET-CONTRACT.md`; OG + AE installed + AE local copy |
| G2 | Dual-runtime real machine-code Reset + Evaluator offline closure | **PASS** | `FERF-02-DUAL-RUNTIME-ORACLE.md`; 72/72 cases, 318/318 checks |
| G3 | Zero native records and Auxiliary contract | **PASS (offline static+execution)** | zero-record skip, auxiliary alignment hazard reproduced, no evaluator for zero records |
| G4 | Resource ownership, Geometry Identity, Update Scope | **PARTIAL** | resource-local catalog/planner implemented; live identity/lifetime UNKNOWN |
| G5 | Read-only diagnostic runtime verification | **NOT RUN** | extended diagnostic built; no game launch |
| G6 | First custom Morph proxy POC | **NOT RUN** | blocked by G4/G5; no write-capable production hook |

## Implemented

- `MorphCatalog` bound by resource, head part, and generation.
- Rejects duplicate names, null records, missing data, non-DIFF records, and
  invalid vertex counts.
- Supports primary ordinal > 255 in the runtime-independent resolver.
- `BatchPlanner` supports Additive and ReplaceMapped modes, preserves native
  contributions, and merges duplicate record addresses before writing.
- Read-only diagnostic now supports default-off reset/commit/batch observers,
  bounded event ring, geometry fingerprints, and no per-call synchronous logs.
- Plugin metadata remains dual-runtime and declares no Address Library use.

## Not implemented / not claimed

- No production write hook.
- No runtime geometry write.
- No game-process hook installation test.
- No custom `FERF_Test_Mouth_Open` asset or in-game visual acceptance.
- No AE feature-commit live validation.

## Verdict

**PARTIAL PASS.** G1–G3 are closed with static and offline evidence. G4 is
implemented at the runtime-independent layer but not proven under live resource
ownership. G5/G6 remain intentionally gated.
