# FERF-01 Acceptance

| # | Requirement | Status | Evidence |
|---:|---|---|---|
| 1 | Local project created | PASS | `E:/Workspaces/FO4/projects/Fallout4ExpressionRetargetingFramework` |
| 2 | Public GitHub repository | PASS | `wushen233/Fallout4ExpressionRetargetingFramework` |
| 3 | Initial `main` push | PASS | bootstrap commit |
| 4 | `feature/ferf-01-foundation` | PASS | branch pushed |
| 5 | Minimal C++/xmake project | PASS | `ferf_core`, `ferf_tests` build and pass |
| 6 | GitHub Actions | PASS (configured) | Windows core + Python jobs |
| 7 | Reference identity verification | PASS | three archive SHA-256 values match |
| 8 | Source reuse classification | PASS | ARDEP, TRIEMF, HeadMorphLimit, and legacy audits complete |
| 9 | Third-party licence audit | PASS | ARDEP GPL+exceptions, TRIEMF no license, HeadMorphLimit no clear license; no code copied |
| 10 | OG/AE binary identity | PASS with discrepancy | OG hash matches; AE historical hash does not |
| 11 | Dual-runtime 54 channels | PASS | independent initializer extraction |
| 12 | Dual-runtime ApplyMorphs | PASS | prologue + call graph |
| 13 | Dispatcher CALL verification | PASS | exact bytes and targets |
| 14 | Morph Record ABI | PARTIAL | strides/fields known; ownership/lifetime unknown |
| 15 | 176/255 index domain | PASS | accessor and lookup branches |
| 16 | NamedApply differences | PASS | OG call vs AE inline |
| 17 | Geometry Evaluator ABI | PASS | 5-argument contract |
| 18 | Native Record Backend feasibility | PARTIAL | NO-GO for direct absolute weights; conditional on reset/delta design |
| 19 | Stable basis / geometry contract | PASS (negative result) | verified additive evaluator; weight 0 is not neutral; native reset point still unknown |
| 20 | HeadMorphLimit reproduction | PASS with historical caveat | 542/542 synthetic replay, 551/551 compaction, 12/12 accessors, max error 0.0; original 9a14/Chocolat assets unavailable |
| 21 | Offline harness | PASS for DIFF/compaction; FERF evaluator oracle pending | HeadMorphLimit Unicorn harness reproduced; Native Geometry Evaluator oracle still FERF-02 |
| 22 | Read-only diagnostic plugin | PASS (build) | `FERF.dll` built; no Address Library dependency; dual-runtime metadata; runtime untested |
| 23 | Unsupported runtime refusal | PASS (static) | runtime gate + fail-closed paths |
| 24 | Hook compatibility inventory | PASS | documented |
| 25 | Architecture and roadmap | PASS | `docs/FERF-ARCHITECTURE.md`, `FERF-ROADMAP.md` |
| 26 | Automated tests | PASS | C++ unit tests, Python catalog/RVA tests |
| 27 | `git diff --check` | PASS | CI and local |
| 28 | Draft PR | PASS | https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/pull/1 |
| 29 | Evidence / CI sync | PASS | docs synced; Windows core and Python jobs green |

## Verdict

**PARTIAL PASS.** The foundation, dual-runtime static audit, catalog, plugin
build, and hook gate are complete. The Geometry Evaluator is now proven
additive; its native reset point is still unknown. Runtime production use is
blocked by that contract and by the absence of in-game validation.
