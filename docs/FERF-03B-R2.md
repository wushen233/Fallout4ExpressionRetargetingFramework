# FERF-03B-R2 CET evaluator coexistence

## Installed identity and evidence

Creation Engine Tweaks Nexus mod 106544, MO2 version 22.0.0.0.
The installed file is cetweaks.dll in the Creation Engine Tweaks mod
overlay's F4SE/Plugins directory. PE AMD64, SizeOfImage BBA000,
timestamp 6B0D9E9A, size 1232384 bytes, SHA-256
0f77ad5fb755b8d29770ce4349ad604881eba919f222f914fdc53a0e6e88400a.
The file's Windows version fields are empty. RSDS GUID
CCDED202-6854-45DC-A273-9D10BE9F8E91, age 1.

The installed cetweaks_default.ini enables bFaceGen_StaticHeadMorphGuard
and bFaceGen_PrivateHeadPartLoad. bCallVanillaFunctions is false. No
cetweaks.ini override was found under this MO2 instance. The matching
CET diagnostic log under overwrite records the private head-part load
path and armor/head-part overlap. Exact runtime config bytes were not
re-read inside the original process. The original running image proved
the evaluator detour existed. CET sources were not required for this
focused audit. The local PE and PDB remained local.

[Creation Engine Tweaks project](https://www.nexusmods.com/fallout4/mods/106544)

## Evaluator contract

The CET installer at module RVA 4ACA0 receives the guard enable byte,
selects OG target 682290 and attaches a wrapper at 4AA80. The
bFaceGen_StaticHeadMorphGuard option appears in installed config and the
binary's option registry. Attachment requires the flag and an accepted
entry signature or known jump form. The Detours-style attachment stores
the original callable in module slot 7B6E28. R1's live prefix reached
this wrapper via E9 and an FF25 relay.

The wrapper saves the Win64 arguments RCX count, RDX records, R8 auxiliary,
R9 weights and the fifth stack argument Geometry. A non-null Geometry
is probed through virtual slot 58h. A non-null interface or null Geometry
runs the original slot once with the five unchanged arguments. A present
shape with a null interface skips the evaluator and runs bounded diagnostic
bookkeeping. For the forwarded branch, DIFF/STAT, record count and array
limits, auxiliary pairing, feature path, basis, locking, FP16 and
accumulation are left to the original evaluator. The guard does not
implement a different evaluator, allocate a replacement batch or cache
record payloads. It keeps diagnostic guard counters and a recent rejected
shape value. PrivateHeadPartLoad is a separate lifetime mechanism and its
presence does not qualify FERF resource ownership.

A local Unicorn probe executed the installed wrapper with synthetic virtual
slot results. The dynamic and null-geometry cases each called a recording
original stub once with five unchanged arguments. The static case called it
zero times. Logging was bypassed through the existing repeated-shape branch
and the security cookie check was stubbed. This compares control flow and
ABI. No differential native/CET output claim is made for zero records,
negative/positive weights, multiple records, feature auxiliary, repeated
evaluation or neutral restoration. Real TRI binding and numerical
qualification remain open.

## Backend and read-only boundary

VanillaNative requires the existing exact evaluator fingerprint.
VerifiedCET requires opt-in and the observed E9/FF25 form, module PE identity,
wrapper location and full wrapper fingerprint. It also checks the
original-function slot, requires its trampoline to jump back to the native
entry after the stolen prefix, and reconstructs the original checksum
from the trampoline prefix and still-present native bytes. This slot and
return edge were identified statically and have yet to be verified in a
new OG process. UnknownModified rejects the joint qualification install.
The native dispatcher, commit and locked writer fingerprints remain
required independently. Installation still patches only the existing
FERF call sites. It does not modify the CET entry or invoke CET's private
functions. FERF forwards once through the public 682290 entry.

During evaluator observations a changed backend is marked unknown and
auxiliary contents are not sampled. Tagged records distinguish backend
identity and caller argument observation from evaluator numeric
qualification. The locked writer comparisons measure the native commit
under its own lock. CET can skip evaluation after the caller reached it.
Production write eligibility remains false for every backend.

## Next isolated run

Use the packaged F4SE overlay with FERF.CET-Qualification.ini copied to
F4SE/Plugins/FERF/FERF.ini. Keep CET and its settings in place. Use the
same isolated OG F4SE entry and check for VerifiedCET and INSTALLED mask
3FFF. If backend identification fails, keep FERF.log and stop this run
at the menu. Otherwise load the existing test save and use two disposable
saves to arm and then export a short window. Keep the matched CSV and
manifest and use the packaged analyzer. Inspect resourceWitnesses,
evaluatorBackend and basisFirstVertexMatches. No write experiment is
authorized by this package. The separate local TRI fixture and Epoch 1
shadow replay remain valid. A target Actor/HeadPart with matching ordered
NIF/TRI and verified live resource ownership is still required.

A clean reference can be prepared by setting only
bFaceGen_StaticHeadMorphGuard=false in an approved isolated CET overlay
and restarting. This comparison has not been run and is optional.
