# FERF-01 — Canonical 54-Channel Catalog

Evidence: **VERIFIED_STATIC** on both runtimes. The names below were extracted
from the fixed animation-name initializer in each executable, not copied from
Skyrim or from a reference project.

| Index | Canonical name | Category | Logical alias |
|---:|---|---|---|
| 0 | BrowSqueeze | Brow | BrowSqueeze |
| 1 | JawFwd | Jaw | JawForward |
| 2 | JawOpen | Jaw | JawOpen |
| 3 | LBrowOutUp | Brow | LBrowOuterUp |
| 4 | LCheekUp | Cheek | LCheekUp |
| 5 | LFrown | Brow | LFrown |
| 6 | LJaw | Jaw | LJaw |
| 7 | LLipCornerIn | Mouth | LLipCornerIn |
| 8 | LLipCornerOut | Mouth | LLipCornerOut |
| 9 | LLwrLidDn | Lid | LLowerLidDown |
| 10 | LLwrLidUp | Lid | LLowerLidUp |
| 11 | LLwrLipDn | Mouth | LLowerLipDown |
| 12 | LLwrLipUp | Mouth | LLowerLipUp |
| 13 | LMidBrowDn | Brow | LMidBrowDown |
| 14 | LMidBrowUp | Brow | LMidBrowUp |
| 15 | LNoseUp | Nose | LNoseUp |
| 16 | LOutBrowDn | Brow | LOuterBrowDown |
| 17 | LSmile | Mouth | LSmile |
| 18 | LUprLidDn | Lid | LUpperLidDown |
| 19 | LUprLidUp | Lid | LUpperLidUp |
| 20 | LUprLipDn | Mouth | LUpperLipDown |
| 21 | LUprLipUp | Mouth | LUpperLipUp |
| 22 | LwrLipFunnel | Mouth | LowerLipFunnel |
| 23 | LwrLipRollIn | Mouth | LowerLipRollIn |
| 24 | LwrLipRollOut | Mouth | LowerLipRollOut |
| 25 | Pucker | Mouth | Pucker |
| 26 | RBrowOutUp | Brow | RBrowOuterUp |
| 27 | RCheekUp | Cheek | RCheekUp |
| 28 | RFrown | Brow | RFrown |
| 29 | RJaw | Jaw | RJaw |
| 30 | RLipCornerIn | Mouth | RLipCornerIn |
| 31 | RLipCornerOut | Mouth | RLipCornerOut |
| 32 | RLwrLidDn | Lid | RLowerLidDown |
| 33 | RLwrLidUp | Lid | RLowerLidUp |
| 34 | RLwrLipDn | Mouth | RLowerLipDown |
| 35 | RLwrLipUp | Mouth | RLowerLipUp |
| 36 | RMidBrowDn | Brow | RMidBrowDown |
| 37 | RMidBrowUp | Brow | RMidBrowUp |
| 38 | RNoseUp | Nose | RNoseUp |
| 39 | ROutBrowDn | Brow | ROuterBrowDown |
| 40 | RSmile | Mouth | RSmile |
| 41 | RUprLidDn | Lid | RUpperLidDown |
| 42 | RUprLidUp | Lid | RUpperLidUp |
| 43 | RUprLipDn | Mouth | RUpperLipDown |
| 44 | RUprLipUp | Mouth | RUpperLipUp |
| 45 | StickyLips | Mouth | StickyLips |
| 46 | UprLipFunnel | Mouth | UpperLipFunnel |
| 47 | UprLipRollIn | Mouth | UpperLipRollIn |
| 48 | UprLipRollOut | Mouth | UpperLipRollOut |
| 49 | Tongue | Tongue | Tongue |
| 50 | LookUp | Look | LookUp |
| 51 | LookDown | Look | LookDown |
| 52 | LookLeft | Look | LookLeft |
| 53 | LookRight | Look | LookRight |

## Ordering evidence

| Runtime | Initializer | Table | Stride | Records |
|---|---:|---:|---:|---:|
| OG 1.10.163 | `0x2A53B20` | `0x5A00F00` | `0x10` | 54 |
| AE 1.11.240 | `0x1074C0` | `0x3216E10` | `0x10` | 54 |

The two extracted name lists are identical. Raw evidence is stored in
`assets/data/native_channels.json`.

## TRIEMF naming conflict

TRIEMF treats index 52 as `LookRight` and index 53 as `LookLeft`. The native
initializer proves the opposite: **52 = LookLeft, 53 = LookRight**. FERF uses
the native names as canonical. This does not justify editing TRIEMF production
code; it is a compatibility fact for any future bridge.

## Contribution columns

Speech, emotion, and final contribution ranges are **UNKNOWN** for FERF-01.
The batch wrapper is proven to read `finalExpression`; that does not prove how
speech and emotion producers fill the three arrays.
