# FERF-01 — ARDEP Expression Core 0.6.2-beta.3 FT1 Audit

**Status:** read-only reference audit. No reference file was modified; no FERF
runtime, game binary, release DLL, or game asset was read.

**Date:** 2026-12-10 (read-only)

**Reference root:** `research-local/references/ARDEP_ExpressionCore_0.6.2-beta.3_FT1`

**Machine-readable inventory:** `research-local/manifests/ardep-inventory.json`

**FERF boundary:** FERF-01 is a read-only diagnostic foundation. The FERF README
states that FERF-01 does not modify native expression arrays, TESNPC morph
sliders, FOD vertices, or dynamic triangle vertices (`FERF README.md:34-36`). ARDEP's
native face path does exactly those writes, so this audit classifies it as
reference material, not as a FERF-01 implementation source.

## 1. Method and evidence standard

- Read the required headers, `Profiles.h`, `GameTasks.h`, `Performance.h`,
  `Arbiter.h`, `HeadDialogue.h`, `build.py`, `COPYING`, `EXCEPTIONS`, the tests,
  the FT1 acceptance note, and the complete `ThirdParty` inventory.
- Calculated SHA-256 and byte sizes with `Get-FileHash` / `Get-Item`.
- Cross-checked 42 `Source` entries and 12 `ThirdParty` entries against
  `FT1-release-manifest.json`; both sets matched with zero hash mismatches. The
  two diagnostics-override files in `Variants/FT1-Diagnostics/Source` also
  matched their declared diagnostics hashes.
- No build, unit test, in-game test, or binary disassembly was performed. Claims
  below are source-level findings unless an artifact explicitly says otherwise.
- Source references use paths relative to the reference root. `path:line` means
  the inspected line range in that file.

## 2. Project identity

| Field | Finding | Evidence |
|---|---|---|
| Project | ARDEP Expression Core | `README.md:1-3`; `FT1-release-manifest.json:2` |
| Release | 0.6.2-beta.3 FT1 | `README.md:3`; `FT1-release-manifest.json:3` |
| Target | Windows x64, Fallout 4 OG 1.10.163, F4SE 0.6.23 | `FT1-release-manifest.json:4`; `Source/README.md:5` |
| Native plugin version | `0x00060002` | `Source/src/Plugin.cpp:236-240` |
| Runtime gate | Query and load reject anything other than `RUNTIME_1_10_163` | `Source/src/Plugin.cpp:240`, `Source/src/Plugin.cpp:253-254` |
| Build output | `ARDEP_ExpressionCore.dll` | `Source/README.md:19`; `Source/build.py:102-109` |
| Build toolchain | MSVC v143 14.38.33130, Windows SDK 10.0.19041.0, Python 3 | `Source/README.md:5`, `Source/README.md:13-17` |
| Standard release archive | `f899b76206e8d7a61582538ff5e78805b39b93e741fdfbb89f2eb06287513e8f` | `FT1-release-manifest.json:7-8` |
| Diagnostics release archive | `328e4a922f14e7f1b478ef9519bc0a5c785c857c07ec4b2f515a30ed4023d8e2` | `FT1-release-manifest.json:91-92` |
| Packaged source identity | 42 source entries matched the standard manifest | `FT1-release-manifest.json:9-88`; local hash verification |

The package is explicitly OG-only. It is not a dual-runtime reference: the
plugin rejects AE at both query and load, and the native paths use OG address
library IDs and OG layout assumptions.

### ThirdParty location

`Source/build.py:12-21` resolves the third-party directory as
`SOURCE.parent / "ThirdParty"`, not `Source/ThirdParty`. The inspected
`Source/ThirdParty` directory contained zero files; the populated directory is
the release-root sibling `ThirdParty`. This is a packaging-layout fact, not a
missing-license claim. The release manifest lists the sibling files and all
twelve entries matched their declared hashes.

## 3. Hash inventory

All hashes are SHA-256, lower-case. Sizes are decimal bytes. Paths in this table
are relative to the reference root.

### 3.1 Required source modules and license files

```text
 10941  343b86c8d4b097f1a551fc4e0e98cbdf4a39d3a6569b47efe7430b3877470235  Source/native/LiveFaceMorph.h
  2431  9424910b0bca9cdb4e922726befe1804768f5f7b4c3d2d46e71d0c8f18c4ee2d  Source/native/FaceMorphData.h
  2915  7a3369294f44c50446f71ff32f1f5af61383a5b652461924305e5b0ddef6fb95  Source/native/TriNames.h
 22249  2ba0b25320847cbe26da22ed6f50d5b3620dfae83152436237cabe70dc29c0a5  Source/native/TriPreview.h
   878  c846dd1daaf68f7a6ddfeb0588491788b6f7caddee8986c8aed5aba6ed799cf2  Source/native/TriRoutes.h
  3566  fbec1992028dded762ce6f9c340e304ef42f57e4ceacd5d55438bbdec4b7364c  Source/native/ModelAdapter.h
 34180  4fc78d2ce908822451899849e80cd6844df7c5e36eb7ea3c0a1ddf260a241d4c  Source/native/FaceSessions.h
 25340  28f1a381c5d61706326f299338f8349b23afb5e9d0b5f60186483bcfbb04b9cd  Source/native/FaceSkinLayer.h
  2434  d09fa93ee3b6846027a7ec5046cab3c32732dadec8ce777e23febd5e36ae99ec  Source/native/FaceRefresh.h
  1944  f5565d3a0f4bf2d0c82a1869b37e2a16ecd141ee569c4ced9371664ff7ac4236  Source/native/MorphValues.h
 22678  3ca2cc63f534c2331be8b7a341e0522265e2de1dc46694acceaec16a121b1d82  Source/src/Profiles.h
  2570  662b3e7659765cc1dfb6bcf2a36420b8064f26e71969679ff687badec9e494e9  Source/src/GameTasks.h
  8692  ee4574bab13fd3225eb2091a83806d3d178b69e89e955d63c8674be3e05cc3f0  Source/src/Performance.h
  6934  f166806fcf6339f90ff28a3bdfe7a143e6e7b933e4e88be907a682f576bde438  Source/src/Arbiter.h
  4781  a03c403679e9a0807a212a106e3c0221411a5102fb8778c5d5377b8f9a797097  Source/src/HeadDialogue.h
  6978  112f82dc9602ea333862eb096d802d9ea97de098c89f3cf5cf9e893a23de0e1d  Source/build.py
 35823  230184f60bae2feaf244f10a8bac053c8ff33a183bcc365b4d8b876d2b7f4809  Source/COPYING
  2068  767e181465a33c5b0ccf0d6b78e3703ca658b0441039b14d3f450dadf2adb0ad  Source/EXCEPTIONS
  1458  8605076085492f861c61163caa1280b2d58f1d0a8bde68a809fe44b41242e033  Source/README.md
```

### 3.2 Third-party and release evidence

```text
 1671958  2a441888c4cbab395dd79e6808f663154df3c1240230593632f2dd196916f858  ThirdParty/CommonLibF4-d8959e385878-source.zip
   35823  230184f60bae2feaf244f10a8bac053c8ff33a183bcc365b4d8b876d2b7f4809  ThirdParty/CommonLibF4-LICENSE.txt
    2068  767e181465a33c5b0ccf0d6b78e3703ca658b0441039b14d3f450dadf2adb0ad  ThirdParty/CommonLibF4-EXCEPTIONS.txt
    1095  469c88770b84f44a867219a557cb366e03a665b53b1b1d0e1c157b64653f497f  ThirdParty/CommonLibF4-legacy-MIT.txt
  194217  405b1019771e25facd02870408248d51542e3940544963b3ba231b3e2a973a11  ThirdParty/commonlib-shared-12e1c6a45623-source.zip
   35149  3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986  ThirdParty/commonlib-shared-LICENSE.txt
    2032  27a35e0c9d21cab2f07081660c9389c6bb990c210341aedbd2980de272e4893d  ThirdParty/commonlib-shared-EXCEPTIONS.txt
   14391  c2ecaeab4096787da70517ce54a21ca327be55bbe7d96e10361118209a167567  ThirdParty/IDDB.cpp
  362720  3d25808d2fc4db86621a46855800c99ab5734999b61c4cbf9470edf631555397  ThirdParty/spdlog-486b55554f11-source.zip
    1354  4ccecab18d1ff0b61174fe3d6c430541625d3ddb865b0d5887db296f883c76e7  ThirdParty/spdlog-LICENSE.txt
    1431  07580f2a3b35709ce703d523f447b242f6dfec7582a8c0df102c7fa2849375f8  ThirdParty/spdlog-bundled-fmt-license.rst
    1225  9a9626a7fd5fd8b09ecf9075078a43e97f2870dae2dbffc7a6f2031d63a1fd72  ThirdParty/第三方组件.md
    4715  5083e29c9d25d1edfadcd276a2ec49b1277a3ea510435b1319491619cf2624ed  README.md
   20688  e1f21437c2bc4386bc5bd022c15f2af6ca9cb34c25bfe309e4912840d5e1179c  FT1-release-manifest.json
    1784  c90abe0233a0a72b1eed15c9265543d36a151d86e5cb6b233046a9c92d163a2c  FT1-交接验收.md
```

The `commonlib-shared` GPL text has a different byte hash from
`Source/COPYING`, but a line-by-line comparison showed identical text; the
byte-size difference is line-ending/packaging, not a different license body.
The `CommonLibF4` GPL and exception files are byte-identical to the ARDEP core
copies. The `commonlib-shared` exception text is also line-for-line identical.

## 4. License finding and redistribution boundary

### 4.1 Primary finding

- The ARDEP native core and build script are declared **GNU GPL version 3 or
  later**, with the **Modding Exception** and the **GPL-3.0 Linking Exception
  (with Corresponding Source)** in `EXCEPTIONS`. Evidence:
  `Source/README.md:3`; `Source/COPYING:1-2`; `Source/EXCEPTIONS:8-36`.
- `COPYING` is the GPLv3 license text. Its application appendix contains the
  usual “either version 3 ... or any later version” example
  (`Source/COPYING:635-640`); the project-level “or later” declaration is in
  `Source/README.md:3`.
- The Modding Exception permits linking the Program with the intended Modded
  Code and distributing the combined work without forcing the Modded Code to
  become GPL, but it requires GPL compliance for the Program code and other
  non-excepted code (`Source/EXCEPTIONS:10-24`).
- The GPL-3.0 Linking Exception grants additional section-7 permission for
  linking with Modding Libraries and requires Corresponding Source for the
  Modding Libraries used in a non-source form (`Source/EXCEPTIONS:26-36`).
- No SPDX identifiers or per-file license headers were found in the inspected
  `Source/native` and `Source/src` files. The license is a project-level notice,
  not a file-by-file SPDX declaration.

### 4.2 Third-party licenses actually present

| Component | Text inspected | Finding |
|---|---|---|
| CommonLibF4 `d8959e385878` | `ThirdParty/CommonLibF4-LICENSE.txt`, `ThirdParty/CommonLibF4-EXCEPTIONS.txt`, `ThirdParty/CommonLibF4-legacy-MIT.txt` | GPLv3 text plus the two exceptions; a separate legacy MIT notice is also present. The exact scope of the legacy MIT notice is not stated inside the inspected notice. |
| commonlib-shared `12e1c6a45623` | `ThirdParty/commonlib-shared-LICENSE.txt`, `ThirdParty/commonlib-shared-EXCEPTIONS.txt` | GPLv3 text plus the two exceptions. `IDDB.cpp` is the package's local replacement for `src/REL/IDDB.cpp` (`ThirdParty/第三方组件.md:9`). Its modification is therefore under the commonlib-shared terms, not a new permissive grant. |
| spdlog 1.16.0 | `ThirdParty/spdlog-LICENSE.txt` | MIT, Copyright (c) 2016 Gabi Melman (`ThirdParty/spdlog-LICENSE.txt:1-3`). |
| fmt bundled with spdlog | `ThirdParty/spdlog-bundled-fmt-license.rst` | MIT-style permission plus the optional embedded-object exception (`ThirdParty/spdlog-bundled-fmt-license.rst:1-27`). |

The third-party inventory document names the upstream revisions
(`ThirdParty/第三方组件.md:3-9`) and says the archives are source snapshots for
review, with the local `IDDB.cpp` required by the build. The release manifest's
twelve `ThirdParty` hashes all matched the packaged files.

### 4.3 Redistribution boundary for FERF

1. **Do not copy ARDEP source into the public FERF repository in the current
   state.** FERF has no license (`FERF README.md:76-81`), while the ARDEP source is
   GPL-3.0-or-later with exceptions. Copying or adapting code would require a
   license decision and corresponding-source compliance; this audit does not
   grant that decision.
2. **Do not copy third-party archives into the public repository.** The
   release-root `ThirdParty` directory is reference material. CommonLibF4 and
   commonlib-shared are GPLv3-based; spdlog and fmt are MIT. If FERF uses them as
   dependencies, retain their notices and comply with the applicable terms.
3. **If FERF later adopts a compatible GPL workflow,** the minimum distribution
   set would include the FERF source, `COPYING`, `EXCEPTIONS`, third-party
   license texts, notices for modified files (especially `IDDB.cpp`), and
   Corresponding Source for any Modding Libraries used in binary form. This is a
   project/licensing decision, not something this audit performs.
4. **Research-only facts remain usable.** Hash values, format observations, and
   behavioral findings can inform an independent implementation. Do not copy
   source text, comments, tables, or profile files into FERF.
5. **No game assets or binaries.** `research-local` is ignored by FERF
   (`.gitignore`); the release manifest's DLL/PEX entries were not inspected or
   redistributed by this audit.

This is a source/license audit, not legal advice. The `legacy-MIT` scope and the
exact effect of the two exceptions should be confirmed by the project owner
before any code-level reuse.

## 5. Per-module classification

Classification policy:

- **REUSE** — incorporate the artifact unchanged. None apply here.
- **ADAPT** — port with material changes under compatible terms. None apply in
  the current no-license, FERF-01 read-only state.
- **REWRITE** — implement equivalent behavior independently; do not copy.
- **REFERENCE_ONLY** — study for design/evidence; no planned FERF-01
  implementation.
- **EXCLUDE** — do not use or redistribute.

**No source module qualifies for code-level REUSE or ADAPT in the current
repository state.** Even where the logic is useful, the combination of
GPL-3.0-or-later obligations, OG-only ABI, hard-coded address IDs, and
FERF-01's no-write boundary requires a clean-room rewrite or reference-only
treatment.

| Module | Classification | FERF-01 disposition and reason | Key evidence |
|---|---|---|---|
| `Source/native/LiveFaceMorph.h` | **REWRITE** (deferred) | Native FOD/dynamic-vertex write path. FERF-01 prohibits these writes; any future native adapter must be independently designed. | `LiveFaceMorph.h:5-30`, `LiveFaceMorph.h:148-207`; `FERF README.md:34-36` |
| `Source/native/FaceMorphData.h` | **REWRITE** | FRTRI003 delta reader for one binary face switch. Useful format facts, but not a general expression parser. | `FaceMorphData.h:15-54` |
| `Source/native/TriNames.h` | **REWRITE** | Strict FRTRI003 name/DIFF parser; useful for a catalog reader, independently implemented. | `TriNames.h:11-65` |
| `Source/native/TriPreview.h` | **REFERENCE_ONLY** | Menu/Papyrus/profile/SAM orchestration with engine-specific addresses and write paths; not a FERF-01 component. | `TriPreview.h:47-75`, `TriPreview.h:112-208`, `TriPreview.h:253-316`, `TriPreview.h:447-493` |
| `Source/native/TriRoutes.h` | **REWRITE** | Small chargen-versus-animation TRI routing policy; cleanly reimplementable. | `TriRoutes.h:8-23` |
| `Source/native/ModelAdapter.h` | **REWRITE** | Actor/base/race/head-part matching and ambiguity rejection; useful identity rules, not code to copy. | `ModelAdapter.h:27-70` |
| `Source/native/FaceSessions.h` | **REWRITE** (deferred) | Session, ownership, priority, restore, save/unload state machine. FERF should independently implement the invariants, not the GPL code or OG path. | `FaceSessions.h:10-42`, `FaceSessions.h:127-196`, `FaceSessions.h:220-292`, `FaceSessions.h:686-704` |
| `Source/native/FaceSkinLayer.h` | **REFERENCE_ONLY** | Overlay NIF clone, skin-palette routing, mount/visibility checks. High engine coupling; outside FERF-01. | `FaceSkinLayer.h:114-149`, `FaceSkinLayer.h:299-447` |
| `Source/native/FaceRefresh.h` | **REFERENCE_ONLY** | Speech/corpse deferred refresh logic tied to an OG engine queue address. | `FaceRefresh.h:8-54`; `TriPreview.h:259-263` |
| `Source/native/MorphValues.h` | **REWRITE** | Transactional before/applied change tracking; useful concept for a future write path, not FERF-01. | `MorphValues.h:9-54` |
| `Source/src/Profiles.h` | **REWRITE** | Strict XML profile schema and head-part binding; FERF should define its own catalog/profile contract. | `Profiles.h:42-81`, `Profiles.h:233-430` |
| `Source/src/GameTasks.h` | **REWRITE** | Epoch-gated main-thread dispatch with cancellation; directly relevant to a fail-closed FERF diagnostic path. | `GameTasks.h:13-61` |
| `Source/src/Performance.h` | **REFERENCE_ONLY** | Optional telemetry and DXGI/memory reporting; useful measurement design, not required for FERF-01. | `Performance.h:21-55`, `Performance.h:136-189` |
| `Source/src/Arbiter.h` | **REWRITE** | Priority/token/issuer/expiry arbitration and dialogue observation; useful future retargeting policy. | `Arbiter.h:15-124`, `Arbiter.h:151-178` |
| `Source/src/HeadDialogue.h` | **REFERENCE_ONLY** | ARDEP Papyrus/dialogue/Idle/SAM integration; not a generic FERF layer. | `HeadDialogue.h:1-99` |
| `Source/build.py` | **REFERENCE_ONLY** | Hard-coded MSVC/CommonLibF4/spdlog build; FERF uses xmake and a dual-runtime profile. | `build.py:12-43`, `build.py:67-109` |
| `ThirdParty/` | **EXCLUDE** | Source snapshots and licenses for reference; do not vendor or redistribute in FERF. | `ThirdParty/第三方组件.md:3-9`; `FT1-release-manifest.json:9-88` |

## 6. Concrete technical findings

### F-01. Runtime identity is OG-only

The query path accepts only `RUNTIME_1_10_163`, and the load path rejects any
other runtime (`Plugin.cpp:236-240`, `Plugin.cpp:253-254`). The native paths use
OG address-library IDs, for example menu detection `REL::ID{1065114}`
(`ModelAdapter.h:8`), alternate head parts `451311/437572/517331`
(`TriPreview.h:162-164`), reference lookup `542603` (`TriPreview.h:245`), and
the face-refresh queue `552812` (`TriPreview.h:262`).

**Consequence:** none of the address-bearing code can be carried into FERF's
dual-runtime design. `RUNTIME_1_10_163` is not a dual-runtime abstraction; it is
an explicit hard gate.

### F-02. `ReadFaceSwitch` requires one identical delta set for every key

`ReadFaceSwitch` parses `FRTRI003` DIFF records and, for every requested key,
builds a candidate `FaceDeltas`. The first requested pose becomes `result`; every
subsequent requested pose is compared with `if (result && *result!=pose) return {};`
(`FaceMorphData.h:34-50`). It also rejects duplicate names and requires all
requested names to be present (`FaceMorphData.h:35`, `FaceMorphData.h:54`).

`LiveFaceMorph::Set` does not map `index` to a distinct pose. It resets only when
the profile has no face-morph TRI or `index < 0` (`LiveFaceMorph.h:148-149`); for
any non-negative index it loads the single `Asset(p)` delta set
(`LiveFaceMorph.h:151`). If the face is already mounted, it returns `Valid()`
without applying a different expression (`LiveFaceMorph.h:150`). `FaceSessions`
passes `index` at the call site (`FaceSessions.h:238`), but the native object
never uses it to select per-key deltas.

**Consequence:** ARDEP's native path is a **single binary face switch**, not a
multi-expression morph evaluator. It can toggle one shared face pose (for
example an eye/eyelid switch) while overlay geometry supplies the visible
expression. It cannot represent FERF's per-channel/per-expression catalog, and
it must not be treated as evidence that one TRI delta set can serve all
expressions.

The profile contract narrows this further: a `FaceMorph` profile must also be a
`nativePreview` profile with a `headSkin` overlay (`Profiles.h:378`). The
`FaceMorph` node/count values are separately bounded (`Profiles.h:317-326`).

### F-03. FOD base positions and dynamic frame positions are both overwritten

`Set` assigns `frameBuffer=shape->positions` and `baseBuffer=f->positions`
(`LiveFaceMorph.h:186`). For every parsed delta it records:

- `base` from the FOD float array;
- `current` from the dynamic FP16 frame buffer;
- `posed = base + delta`;
- `appliedFrame = current + delta`.

Then it writes the **FOD base array** with `baseBuffer[e.index]=e.posed` and the
**dynamic frame buffer** with `WriteFrame(...)` (`LiveFaceMorph.h:198-202`). This
is not a transient render-only write: it mutates the FaceGen base-morph
extra-data array retained by the shape.

`Reset` restores the base array only when `fod->positions==baseBuffer`,
`fod->count==head->numVertices`, and the current base value still equals the
value ARDEP installed (`LiveFaceMorph.h:123-127`). For the frame buffer, it
restores exactly when the current value equals the recorded applied value; if
FaceGen or another writer has changed the frame, it applies an inverse only when
the current value is closer to `posed` than to `base`
(`LiveFaceMorph.h:129-136`). This is a heuristic, not a transactional restore.

`Valid` is also heuristic: it requires the base values to still equal `posed`,
then counts only vertices whose delta is large enough (`SqrLength()>=9`) and
accepts if no sentinels exist or at least 90% are closer to `posed` than to
`base` (`LiveFaceMorph.h:99-107`). A changed `head->frame` is logged but does
not itself fail the check (`LiveFaceMorph.h:107-110`).

**Consequence:** FERF-01 must not copy this path. A future write path needs a
clear ownership model for the FOD array, a non-heuristic restore contract, and
an explicit decision whether mutating the base array is acceptable at all.

### F-04. ABI claims are reverse-engineered, and the stride expression needs independent proof

`FOD` and `Dynamic` are local reconstructions (`LiveFaceMorph.h:5-13`). Their
`static_assert`s confirm only the offsets the author chose relative to the SDK's
`NiExtraData` / `BSTriShape`; the inspected CommonLibF4 snapshot has no
`BSDynamicTriShape` class declaration and only RTTI IDs for
`BSFaceGenBaseMorphExtraData`. The asserts therefore do not prove the engine
layout.

The dynamic layout is:

```text
BSTriShape (0x170 bytes; numTriangles at 0x160, numVertices at 0x164)
  +0x170  size
  +0x174  frame
  +0x178  BSSpinLock
  +0x180  positions
```

That layout is asserted at `LiveFaceMorph.h:15` against the local structure, not
against an engine-header `BSDynamicTriShape`.

For vertex addressing, `Set` computes:

```text
stride = (shape->vertexDesc.desc >> 2) & 0x3C
```

(`LiveFaceMorph.h:171`), requires `stride >= 8`, checks
`numVertices*stride <= size` (`LiveFaceMorph.h:182`), and reads/writes the first
six bytes of each vertex as three FP16 values (`LiveFaceMorph.h:75-86`). The code
assumes XYZ starts at byte offset 0 and that the extracted field is the byte
stride.

The bundled CommonLibF4 header defines `BSGraphics::VertexDesc` with:

- `GetAttributeOffset(VA_POSITION) == (desc >> 2) & 0x3C`
  (`ThirdParty/CommonLibF4-d8959e385878-source.zip!include/RE/B/BSGraphics.h:668-670`);
- `GetSize() == (desc & 0xF) * 4`
  (`ThirdParty/CommonLibF4-d8959e385878-source.zip!include/RE/B/BSGraphics.h:698-700`);
- `vertexDesc` at `BSGeometry` offset `0x150`
  (`ThirdParty/CommonLibF4-d8959e385878-source.zip!include/RE/B/BSGeometry.h:49`).

Thus ARDEP's expression is the SDK's **position-attribute offset** expression,
not `GetSize()`. The inspected SDK does not document that this field is a stride
or that position data is at offset 0. The comment at
`LiveFaceMorph.h:179-181` asserts that the 1.10.163 FOD constructor uses
`ConvertHALFToNiPoint3Stream` with this descriptor stride and that renderer
`FULLPREC` flags do not change the encoding, but that is an author comment, not
an independent header/engine proof.

**Consequence:** this is a material unsafe assumption. FERF must determine the
actual position offset, vertex size, and buffer layout from both supported
runtimes; copying the formula or the FP16-at-offset-0 assumption is not
justified.

### F-05. Ownership and lifetime have gaps

The native object holds `NiPointer<Dynamic> head` and `NiPointer<FOD> fod`, but
keeps raw `baseBuffer` and `frameBuffer` pointers (`LiveFaceMorph.h:20-25`). It
requires the FOD's reference count to be exactly 1 before acquisition and
exactly 2 after acquisition (`LiveFaceMorph.h:177-178`,
`LiveFaceMorph.h:97`). It also maintains a process-global
`activeBuffers` set to reject duplicate ownership by this DLL
(`LiveFaceMorph.h:30`, `LiveFaceMorph.h:184-197`).

The FOD `NiPointer` keeps the extra-data object alive, but it does not create a
separate lifetime guarantee for the raw position allocation. `FaceSessions::Restore`
resolves the handle, may set `a` to null, and still calls `s.faceMorph.Reset()`;
it does not require a live actor or 3D object before Reset
(`FaceSessions.h:127-135`). `Reset` can therefore read/write through
`head->positions` after the actor's 3D/FaceGen state has been detached or
rebuilt; `SameStorage` checks pointer equality, counts, and size, not whether
the allocation is still alive (`LiveFaceMorph.h:88-92`). This is not proof of a
use-after-free in the tested game, but it is an unresolved lifetime assumption
that a future FERF implementation must not inherit blindly.

The code explicitly acknowledges that a detached actor can still have a FOD
retained by another consumer and tries to restore only the exact array/values
it acquired (`LiveFaceMorph.h:121-136`). That is a conflict-detection heuristic,
not a cross-mod ownership protocol.

`FaceSessions::Restore` restores TESNPC slider values only when the re-resolved
base is the same object and `base->morphSliderValues==s.values`
(`FaceSessions.h:140-147`). If another mod/engine replaces the map pointer, the
session skips restoration and then clears itself with `s={}`
(`FaceSessions.h:148-153`), losing the change ledger. This may preserve the
external winner, but it also makes restoration conditional and unverifiable
without in-game conflict tests.

Finally, `BindSlider` creates a `RE::malloc`-allocated `Slider`, inserts it into
the shared `race.morphSliders` table, and never removes or frees it
(`TriPreview.h:300-316`). This is a deliberate runtime-lifetime allocation for
engine rebuilds, but it is also global mutation and a leak-like lifetime
commitment. FERF must not use this as a model for its own catalog.

### F-06. Actor/model identity is strong in intent but uses raw pointer stamps

`Session` stores `actorID`, `baseID`, `ObjectRefHandle`, `TESNPC*`, `TESRace*`,
`values*`, and a `lifecycle::Model` of root/face/shape pointers
(`FaceSessions.h:10-28`). `Check` compares life state, FormID, handle, base,
race, and the morph-values pointer (`FaceSessions.h:156-159`); it then checks the
rigid layer, face layer, and native face morph (`FaceSessions.h:160-161`) and
the model lifecycle (`FaceSessions.h:162-164`).

`ModelOf` stores raw pointers as `uintptr_t` stamps
(`ModelAdapter.h:55-61`); `lifecycle::CheckModel` allows a rebind only when the
root is unchanged, the face is present, a refresh is pending, and the time is
within `refreshUntil` (`Lifecycle.h:11-18`). The model generation is a
plugin-local counter, not an engine object generation.

This has three consequences:

- Pointer-address reuse (ABA) can make a new shape/face look like the old one if
  FormID, handle, base, and race also match. The identity checks reduce but do
  not eliminate that risk.
- In the `ServiceAutomatic` path, `SameTarget` requires exact model equality
  (`FaceSessions.h:323-326`) and is called before `Check`
  (`FaceSessions.h:424-426`); a changed face/model is canceled there rather than
  reaching the `rebuiltFace` rebind branch.
- Manual sessions go through `WatchManual` (`FaceSessions.h:310-322`) and can
  reach the one-rebind path. The VM `WithActor` read path also calls `Check` on
  an active automatic session (`TriPreview.h:376-388`), so rebind behavior is
  path-dependent rather than uniform.

`LiveFaceMorph::Find` additionally checks that the candidate shape is rooted in
the face node and that `FindReferenceFor3D` points to the actor
(`LiveFaceMorph.h:49-60`). A null `FindReferenceFor3D` result is accepted; only
a non-null result pointing to a different actor is rejected.

**Consequence:** FERF should treat an identity mismatch as a fail-closed
session cancellation, but should prefer an engine-provided generation/identity
when available. Do not assume that pointer equality is a durable model identity
across FaceGen rebuilds, actor unload, or address reuse.

### F-07. Concurrency is disciplined at the game-queue boundary, but not self-contained

`gamescene::Dispatch` snapshots an epoch, refuses work while suspended, runs
inline when already on a queue callback, avoids blocking the real main thread,
and uses a one-shot `claimed` flag plus a 150 ms deadline so a timed-out caller
can prevent a late queue write (`GameTasks.h:13-61`). `Plugin.cpp` posts timer
work to the F4SE task queue and checks the epoch again inside the callback
(`Plugin.cpp:157-178`). `FaceSessions` states that only the game queue and
synchronized world-transition callbacks may touch sessions
(`FaceSessions.h:1-2`), and its dialogue/end entry points take `mutex`
(`FaceSessions.h:493-527`, `FaceSessions.h:686-704`).

`LiveFaceMorph` takes the shape's `BSSpinLock` for `Valid`, `Reset`, and the
acquisition/write section (`LiveFaceMorph.h:96`, `LiveFaceMorph.h:119`,
`LiveFaceMorph.h:165`). However, its static `cache` and `activeBuffers` have no
internal lock (`LiveFaceMorph.h:29-30`); they rely on every caller already being
serialized by the game queue or the higher-level `mutex`. The `BSSpinLock` is an
engine lock implementation backed by an address-library function
(`ThirdParty/CommonLibF4-d8959e385878-source.zip!include/RE/B/BSSpinLock.h:17-51`);
there is no evidence in this source that the renderer takes the same lock for
all reads of the dynamic buffer.

`Performance::Report` is explicitly a separate Windows timer-queue worker that
does not access game objects, and it uses its own report mutex
(`Performance.h:136-139`). That separation is sound in design, but the
diagnostic logging implementation was not audited for cross-thread safety.

**Consequence:** the dispatch/token design is the most reusable part of the
reference, but a future FERF write path needs a single, documented owner for
each buffer, a runtime-specific engine lock strategy, and tests for late
callbacks and unload races. Do not assume ARDEP's lock is the renderer's lock.

### F-08. Rebuild/reset/restore is asymmetric and does not force a FaceGen refresh

`LiveFaceMorph::Valid` rejects the session if `Find(a,p)!=head.get()`
(`LiveFaceMorph.h:95-96`). In `Check`, this check runs before the model
lifecycle check (`FaceSessions.h:160-164`), so an active native face-morph
session whose FaceGen shape was replaced is rejected before `CheckModel` can
return `rebuiltFace`.

`FaceSessions::Restore` resets the rigid layer, face layer, and native face
morph, releases covers, restores the manual slider ledger, and only calls
`Refresh` when the slider `changes` ledger reports a change
(`FaceSessions.h:127-151`). `LiveFaceMorph::Reset` increments `head->frame` if
it restored values (`LiveFaceMorph.h:138`) and the acquisition log explicitly
says `faceRefresh=false` (`LiveFaceMorph.h:204`). There is no explicit
`QueueFaceRefresh` for a face-morph-only restore.

**Consequence:** after a FaceGen rebuild, automatic sessions may be canceled
rather than rebound, and a face-morph restore relies on the frame-buffer write
plus any later engine update, not on an explicit FaceGen rebuild. The FT1
acceptance note says NPC eye rendering and save/load expression recovery still
need in-game validation (`FT1-交接验收.md:17`); this audit did not perform that
validation.

### F-09. Save/load lifecycle restores before saving, then discards the session

`kPreSaveGame` sets `saving`, increments the epoch, and calls
`tripreview::End(true,true,true)` (`Plugin.cpp:205-213`). `kPostSaveGame` clears
the saving flag (`Plugin.cpp:215-220`). `kPreLoadGame` calls
`Invalidate(false,true)`; `kPostLoadGame` calls `Invalidate(success)`
(`Plugin.cpp:223-227`). The serialization setup only assigns a unique ID and a
revert callback (`Plugin.cpp:312-321`); it does not register save/load data or
persist expression state.

`End` restores or resets every session, clears the arbiter, foreground,
catalog, records, dialogue map, and resource checks, and resizes the automatic
slot deque (`FaceSessions.h:686-704`). `sameWorldSave` only preserves the
corpse-hold bookkeeping and resets `lastModel`; it does not persist an
expression. `End(false)` explicitly resets geometry without restoring it
(`FaceSessions.h:688-694`).

**Consequence:** the observed save/load behavior is “restore the temporary
geometry/sliders before the save, end the sessions, and start clean after
load.” It is not a persistent expression-state system. Whether the engine
retains the correct eye/face appearance after load is an in-game question and
is marked UNKNOWN below.

### F-10. Profile parsing is strict; overlay mounting is a separate high-risk subsystem

`Profiles::Read` rejects DTD processing, limits XML depth to 4, bounds the file
to 131072 bytes, requires known attributes, rejects duplicate semantics, and
validates cross-field constraints (`Profiles.h:233-245`,
`Profiles.h:355-393`). `Load` sorts files, parses independently, and excludes
duplicate profile IDs or duplicate `(plugin, localID, TRI)` records
(`Profiles.h:397-430`). `HeadPartBindings::Add` disables an ambiguous
headpart/TRI pair rather than choosing by load order (`Profiles.h:119-140`).
These are good fail-closed design lessons.

The overlay path is much more engine-specific: `FaceSkinLayer::ReadEndpoints`
requires every prototype child to be either the named head proxy or a skinned
triangle shape named exactly like an expression, rejects alpha blending and
unskinned geometry (`FaceSkinLayer.h:271-297`); `Mount` demands an authored
inverse bind, clones the NIF, validates clone geometry/vertex descriptors,
routes the skin palette through marker/private-head/head-local strategies, and
checks scene ownership after attachment (`FaceSkinLayer.h:319-447`).

**Consequence:** the profile conflict policy is a useful concept; the overlay
mount is not a FERF-01 dependency. Any future overlay work must be treated as a
separate engineering project with its own asset and ownership acceptance tests.

### F-11. What the packaged tests actually cover

`Tests/run.py:9` compiles and runs `arbiter_checks`, `arbiter_queue_checks`, and
`arbiter_menu_checks`. `arbiter_checks` exercises all 720 arrival orders for six
live sources and priority/preemption assertions (`Tests/arbiter_checks.cpp:24-52`).
`arbiter_queue_checks` exercises suspension, main-thread inline execution,
nested queue dispatch, cancellation, epoch rejection, and in-flight completion
(`Tests/arbiter_queue_checks.cpp:42-93`). `arbiter_menu_checks` exercises the
menu/preset/signed-slider logic with stubs (`Tests/arbiter_menu_checks.cpp:116-177`).
`PolicyChecks.cpp` exercises `TriRoutes`, `Changes`, signed-side writes, and
restoration (`Source/src/PolicyChecks.cpp:10-66`).

No inspected test calls `ReadFaceSwitch`, `LiveFaceMorph::Set`,
`FaceSkinLayer::Mount`, or `FaceSessions::SyncDialogue`. The native FaceMorph
path is therefore established here by code inspection and the FT1 acceptance
note, not by a unit test. FT1 itself says only offline build/package/script/load
checks were covered and that NPC eye rendering, save/load expression recovery,
and third-party integration override order still require in-game validation
(`FT1-交接验收.md:13-17`).

## 7. What FERF may reuse conceptually

These are design/evidence lessons, not permission to copy code:

1. **TRI routing:** distinguish writable chargen TRI paths from read-only
   animation references, preserve first-seen order, and reject empty/duplicate
   paths (`TriRoutes.h:8-23`).
2. **TRI parsing discipline:** verify `FRTRI003`, exact vertex/triangle
   counts, optional UV layout, modifier sections, and end-of-file; reject
   malformed or oversized inputs (`TriNames.h:11-65`).
3. **The binary switch constraint:** if a single switch is desired, all
   requested keys must resolve to the same non-empty delta set. If keys differ,
   the one-switch model is invalid; FERF needs a different state model
   (`FaceMorphData.h:15-54`).
4. **Base-versus-frame distinction:** record whether a value belongs to the
   FOD base array or the dynamic FP16 frame, and verify the exact shape/stride
   before writing. This is a research finding, not a write recipe
   (`LiveFaceMorph.h:186-202`).
5. **Quantized write-back:** when writing FP16, read the value back after
   conversion and store the actual applied value, not the ideal float
   (`LiveFaceMorph.h:200-201`).
6. **Transactional value tracking:** store the prior value and the applied
   value; restore only if the current value still equals the applied value
   (`MorphValues.h:20-54`). This preserves external edits better than
   unconditional overwrite.
7. **Identity tuple:** session identity should include FormID, object handle,
   base record, race, and model/root/face/shape stamps; a values-map pointer
   check protects slider ownership (`FaceSessions.h:10-28`,
   `FaceSessions.h:156-181`).
8. **Priority/token arbitration:** source priority, expiry, token identity,
   issuer separation, and death/safety invalidation are useful policy
   invariants (`Arbiter.h:15-124`).
9. **Epoch-gated dispatch:** reject stale work on a world transition, never
   block the game thread, and use a one-shot claim so a timed-out caller cannot
   permit a late write (`GameTasks.h:13-61`).
10. **Fail-closed checks:** exact profile matching, duplicate-profile
    rejection, exact shape/node counts, shared-FOD rejection, and duplicate
    buffer-owner rejection (`ModelAdapter.h:35-54`, `Profiles.h:119-140`,
    `LiveFaceMorph.h:49-60`, `LiveFaceMorph.h:177-185`).

## 8. What must be rewritten or rejected

1. **Any direct FOD/dynamic-vertex write.** FERF-01 forbids it
   (`FERF README.md:34-36`). If a later FERF stage needs it, write a new,
   independently reviewed native design with an explicit data-ownership
   contract.
2. **All OG address-library IDs and layout structs.** `RUNTIME_1_10_163`,
   `1065114`, `451311`, `437572`, `517331`, `542603`, `552812`, the `FOD`
   layout, and the `Dynamic` layout are not dual-runtime abstractions. FERF
   needs separate OG/AE profiles and independent ABI evidence.
3. **The one-switch expression model.** Do not treat `FaceMorphData` as a
   general per-key morph reader. A 54-channel catalog cannot be built on
   “all keys must have identical deltas.”
4. **The `VertexDesc`/FP16 assumption.** Independently determine position
   offset, vertex size/stride, attribute layout, and FP16/quantization for
   every supported runtime. The inspected SDK does not establish ARDEP's
   interpretation.
5. **The heuristic restore/visibility protocol.** A future FERF write path
   needs a deterministic owner/generation/restore design, not `refCount==2`,
   `activeBuffers`, and a 90% vertex-closeness check.
6. **Race slider table injection.** Do not insert heap `Slider` objects into
   `race.morphSliders` or rely on process-lifetime leaks. Design a catalog
   binding layer that does not mutate shared race tables.
7. **Overlay NIF cloning and skin routing.** Treat `FaceSkinLayer` as a
   separate high-risk subsystem; do not carry it into FERF-01.
8. **ARDEP profile XML, menu/Papyrus classes, SAM integration, and build
   scripts.** Define FERF's own schema and build via xmake; keep the reference
   out of the public tree.

## 9. Unsafe assumptions to carry forward as risks

- A single binary face switch is sufficient for multiple expressions.
- The FOD base array is safe to modify and can always be restored later.
- `(vertexDesc.desc >> 2) & 0x3C` is the vertex byte stride.
- Position XYZ is always the first six bytes, FP16, independent of the
  attribute flags.
- A `BSSpinLock` on the shape protects every engine/renderer access.
- `NiPointer` keeps the raw `positions` allocation alive after detach/rebuild.
- Raw model pointers are stable identities across FaceGen rebuilds.
- Automatic sessions can rebind after a model change; the inspected path
  actually cancels them before the rebind branch.
- Replacing `morphSliderValues` can be detected and safely abandoned without
  losing state.
- Inserting `Slider` objects into a race table is a safe global operation.
- Save/load persistence is restored by an expression system; ARDEP only
  restores before save and clears sessions.
- GPL-licensed ARDEP code can be copied into a currently unlicensed repository.

## 10. Explicit UNKNOWN items

| ID | Unknown | Why it remains unknown |
|---|---|---|
| U-01 | AE 1.11.240 `FOD`/`Dynamic` layout, vertex encoding, and address IDs | The reference rejects AE at query/load (`Plugin.cpp:236-254`); no AE code or test exists in the inspected source. |
| U-02 | Actual in-game visual result of FOD base + dynamic FP16 writes | This audit did not run the game; FT1 says NPC eye rendering still needs in-game validation (`FT1-交接验收.md:17`). |
| U-03 | Save/load appearance, expression release, and corpse behavior | No serialization data is registered (`Plugin.cpp:312-321`); FT1 explicitly lists save/load expression recovery as unverified (`FT1-交接验收.md:17`). |
| U-04 | Whether the raw `head->positions` / `fod->positions` allocations remain valid after 3D unload or FaceGen rebuild | `Reset` writes through raw pointers after actor resolution can be null (`FaceSessions.h:127-135`); no allocation-lifetime proof was found. |
| U-05 | Whether the `VertexDesc` field is a byte stride and whether XYZ is at offset 0 | The SDK expression matches `GetAttributeOffset(VA_POSITION)`, while `GetSize()` is the low-nibble size (`BSGraphics.h` in the CommonLibF4 archive); ARDEP supplies only a comment. |
| U-06 | Whether the engine renderer takes the same `BSSpinLock` for all buffer reads | The lock implementation is an address-library function (`BSSpinLock.h:17-51`); no renderer call-site evidence was inspected. |
| U-07 | External-mod/shared-FOD conflict behavior | ARDEP tries `refCount` and per-vertex value checks (`LiveFaceMorph.h:121-136`), but no multi-consumer test or in-game repro exists in the inspected evidence. |
| U-08 | Automatic-session rebind/rebuild timing | `SameTarget` blocks changed models before `Check` (`FaceSessions.h:323-326`, `FaceSessions.h:424-426`); actual FaceGen rebuild timing was not tested. |
| U-09 | Overlay owner/visibility semantics after attach/detach | `FaceSkinLayer` checks `FindReferenceFor3D` and world bounds (`FaceSkinLayer.h:319-447`), but no in-game overlay acceptance was performed. |
| U-10 | Full FRTRI003 variant coverage | The parsers accept specific header/flag/layout combinations (`TriNames.h:12-63`, `FaceMorphData.h:19-54`); no corpus of race/head-part TRIs was tested. |
| U-11 | Exact scope of CommonLibF4's legacy MIT notice and the legal effect of “or later” | The package includes GPLv3, two exception texts, and a legacy MIT notice; the inspected files do not state which historical files the MIT notice covers. Legal interpretation was not performed. |
| U-12 | Build/test reproducibility in the current workspace | This audit did not run `Source/build.py` or `Tests/run.py`; no current-toolchain build or test result is claimed. |
| U-13 | Full third-party source review | Only archive manifests, license files, and selected SDK headers were inspected; the third-party bodies were not audited line by line. |

## 11. Recommendation

- Keep ARDEP and its `ThirdParty` snapshots out of the public FERF tree. Keep
  them in `research-local` and cite their hashes.
- In FERF-01, use only the conceptual invariants above; do not implement
  FOD/dynamic writes, `FaceMorph` binary switching, overlay mounting, or race
  slider injection.
- Before any future native write design, require: independent OG/AE ABI probes,
  a buffer-lifetime/ownership contract, a deterministic restore strategy,
  runtime-specific lock validation, and in-game acceptance for face rebuild,
  save/load, unload, and multiple consumers.
- Do not adopt ARDEP's one-switch model as the FERF catalog model. It is an
  eye/face binary switch that depends on identical deltas for every key.
- Resolve the FERF license decision before any code-level reuse. If GPL
  compatibility is chosen, update the project license/notices and provide
  corresponding source; that is separate from this audit.
