# FERF-03C native retarget executor

## Current candidate

Branch `feature/ferf-02-native-record-poc`, version `0.3.0` development
candidate. The executor is implemented but the live write gate is not
accepted. A read-only shadow run is the next required experiment.

The prior 0.2.7 evidence is retained: 16,264 rows, 76 complete updates,
684 strict witnesses, 608 resource witnesses, VerifiedCET, and the 3,876
writer comparisons. It does not identify an Actor or HeadPart by name.
The live 2,341-vertex writer group is consistent with the Shinano Head
geometry selected for this experiment, but the correspondence is not
proved until the target Actor/HeadPart run is captured.

## Selected resource

The isolated test profile uses the installed Avatars Race mod and the
Shinano head asset:

| Item | Value |
| --- | --- |
| Race | `ShinanoRace` |
| HeadPart | `Shinano_Head`, ESL form `0xFE0579AA` (local object `0x000009AA`) |
| Actor target | player FormID `0x14` for the first isolated save |
| Mesh NIF | `Avatars/Shinano/Head.nif` |
| NIF SHA-256 | `92a88b14fe9777313b58f1f0af7d2a464ec34975f6a990e033a7fa7443d17854` |
| Shape name | `head` |
| Original TRI | `Meshes/Avatars/Shinano/Head.tri` and `Headchargen.tri` |
| Edited TRI | Both paths in the test overlay |
| Vertex/triangle domain | `2341 / 4368` |
| Edited TRI SHA-256 | `31956ffefd623152d2db500afa3115103c41eed7f3b6834ab374842334dacc0f` |
| Custom record | `FERF_Test_Mouth_Open` at file ordinal 54 |
| Source record | `JawOpen` at file ordinal 33 |
| Neutral FNV | `0AB5D91FDDE14722` |
| Ordered topology FNV | `F2B0E3A661DAC39E` |

`Headchargen.tri` contains the same 2,341/4,368 geometry domain and gets the
same custom record at ordinal 142. Its edited SHA-256 is
`0afcbd2a1b2c4538c2264a864abc565bf5e79ccd8dc16efd34a3780be90f50fd`.

The edited TRI is generated from the owner-installed third-party asset.
It is local test material under `build/` and must not be published or
installed in the formal MO2 profile. The NIF is not changed. The new
record copies the existing JawOpen delta and uses the non-native name.

The record table is resolved at runtime by the engine-interned name handle;
file ordinal is only an asset-generation detail. The runtime checks a
single matching primary table entry, name handle, primary DIFF type,
data pointer, model vertex domain, and topology. It does not retain a
record pointer across resource rebuilds.

## Executor seam

The executor does not replace `ApplyMorphs`. It wraps the existing OG
batch CALL at `0x685E0E` and the evaluator CALL at `0x683DFB`. Native
records/weights/auxiliary are kept as an unchanged prefix. The custom
record is appended last. A native batch with zero resolved records uses
the post-`ApplyMorphs` fallback only when the wrapper observed no
evaluator call, reset/commit and basis checks passed, and one proxy is
valid. The evaluator is invoked once through public entry `0x682290`.
CET's `bFaceGen_StaticHeadMorphGuard` remains installed and is never
bypassed. Non-null consumed auxiliary entries, secondary/STAT records,
unsupported types, duplicate proxy names, topology mismatch, missing
reset/commit, basis mismatch, and second evaluator entries fail closed.

The native lock helper `0x1BC3460`/`0x1BC3490` is used only for a bounded
basis preflight. The `0x682366` dynamic-copy call is observed for
evidence. These native sites and the writer/comparison paths have
independent fingerprints before installation.

## Baseline replay

The accepted Epoch 1 input set contains 733 strict dispatch vectors. The
C++ shadow replay exercises 260 positive JawOpen inputs, 473 omissions,
and no explicit zero. Both Additive and ReplaceMapped planning preserve
the native prefix and append the custom contribution in the latter.
Omission is not converted to neutral. The generated test TRI is separate
from the four-vertex offline fixture.

## Run order

1. Install the local FERF-03C package as a standalone test overlay in the
   existing isolated OG profile. It contains the DLL, the edited Shinano
   TRI, and two experiment INIs. Keep TRIEMF disabled and leave the
   formal MO2 profile untouched.
2. Select or load a test save whose player is a Shinano-race actor. Use
   `FERF.Shinano-Shadow.ini` as `Data/F4SE/Plugins/FERF/FERF.ini`. The
   expected shape name is `head`; the target actor is `0x14`. The package
   overlays both `Head.tri` and `Headchargen.tri` because the runtime may
   choose either FaceGen asset path.
3. Start OG F4SE, check `FERF.log` for version `0.3.0`, `VerifiedCET`,
   asset validation, and an installed observer mask. Save into a
   disposable slot to arm a 1.5 s window, then speak or make a jaw/face
   motion. Save or begin loading the save to export.
4. Inspect the matching CSV, JSON and log. `retarget.shadowPlans` must
   be positive, `rejectedPlans` must be understood, and the resource
   lookup must be stable. A shadow plan is not permission to write.
5. Only after reviewing the shadow result, use
   `FERF.Shinano-WriteCandidate.ini`. That file is provided for the
   isolated write experiment but is not the default. The write route
   requires three stable target updates, a matching topology, reset and
   commit, a basis preflight, and exactly one evaluator call. If any
   condition fails, native passthrough remains active.

The first write test should compare a settled neutral face, positive
JawOpen, explicit zero/omission followed by reset, and a second repeated
update. A mouth opening without reset must not be treated as neutral.
The custom record copies JawOpen, so an Additive test may visibly double
the native jaw motion; that is expected for this first trace, not proof
of final retarget design.

## Remaining gates

Actor/HeadPart identity is now selected but still needs live confirmation.
The local HDPT object ID is 0x010009AA and the player reference is
0x14; the runtime shape name is read from the actual geometry. The full
resource generation/ownership token is not yet proven. The current
implementation uses stable synchronous pointers plus topology and a
bounded reset-to-entry basis check, but it does not claim a complete
engine generation system. L3/L4 full-model reads, production writes,
secondary/STAT/Auxiliary feature paths, and AE execution remain closed.
