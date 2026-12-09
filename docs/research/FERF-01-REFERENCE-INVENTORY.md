# FERF-01 — Reference Inventory

All archives were verified by SHA-256 before extraction. Reference material is
kept under ignored `research-local/references/`; it is not part of the public
repository.

## ARDEP Expression Core 0.6.2-beta.3 FT1

| Field | Value |
|---|---|
| Archive | `ARDEP_ExpressionCore_0.6.2-beta.3_FT1_Source.zip` |
| SHA-256 | `1d89af369863bb6f16b35bae9233361b5c8eefb274014aaa1a26ffaf6bf776af` |
| License | GPL-3.0-or-later with Modding and GPL-3.0 Linking Exceptions |
| Runtime | OG 1.10.163 only |
| Audit | `docs/research/FERF-01-ARDEP-AUDIT.md` |
| Classification | `REFERENCE_ONLY` for the current unlicensed FERF state; no code-level `REUSE` or `ADAPT` |

Key findings: `ReadFaceSwitch` requires identical deltas across declared keys;
`LiveFaceMorph::Set` is a binary switch, not a continuous evaluator; it mutates
both FOD base positions and dynamic FP16 vertex buffers. It is useful as an
Extended Geometry Backend and lifecycle reference, not as a production
per-frame driver.

## TRIEyeMovementFramework

| Field | Value |
|---|---|
| Archive | `TRIEyeMovementFramework.zip` |
| SHA-256 | `1703bab9fe1484c14552ab75a8d8eb3f5718ec7d4afd07c39186600d5536665b` |
| Archive Git HEAD | `1effc42ae0f9fccea576c1d522cac442cbc3130d` |
| Working tree | Dirty; audit reads files on disk, not HEAD alone |
| Target | OG 1.10.163 and AE 1.11.221 in its own project |
| Audit | `docs/research/FERF-01-TRIEMF-AUDIT.md` |
| Classification | Native FaceGen dispatcher research, runtime gates, geometry identity, and hook-site reference; do not inherit the large `main.cpp` |

The project's AE target is 1.11.221. FERF targets 1.11.240. Its RVAs and hook
dispositions must not be reused without independent verification.

## HeadMorphLimit 0.3.0

| Field | Value |
|---|---|
| Archive | `HeadMorphLimit_0.3.0_源码与验证.zip` |
| SHA-256 | `61e2806d9413f9b47cae3a8898dcf36a7e84fc915d22d7747c2768813d52816c` |
| `OGNamedLimit.h` | 3,297 bytes, SHA-256 `6264d6174b8b9336d152be2871da21c397e44801a2dbe09610f1e34424e93b82` |
| Audit | `docs/research/FERF-01-HEADMORPHLIMIT-AUDIT.md` |
| Classification | `REFERENCE_ONLY`; independent synthetic reproduction passed |

The package has no clear redistribution license. Its declaration of a 0.3.0
DLL and runtime ZIP could not be verified because neither artifact is present.
The historical locked image `9a147a35…` and original Chocolat TRI assets are
also absent. A new hash-checked synthetic manifest against the available OG
image produced 542/542 records, 551/551 compaction probes, 54/54 representative
weights, and 12/12 accessor probes with zero failures.

## Historical projects

| Project | Path | Use |
|---|---|---|
| HeadMorphExtensionPOC | `E:/Workspaces/FO4/projects/HeadMorphExtensionPOC` | Read-only geometry/FaceGen observation reference |
| LooksMenuFaceMorphLab | `E:/Workspaces/FO4/projects/LooksMenuFaceMorphLab` | Read-only legacy morph/UI reference |

Audit: `docs/research/FERF-01-LEGACY-PROJECTS.md`. Old LooksMenu/F4SE ABI is
not valid for the current runtimes.
