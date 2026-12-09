# FERF-01 — Legacy Head-Morph Projects Audit

Status: read-only static audit, 2026-12-10. No build was run and no game
runtime was exercised for this document.

## 1. Scope and inputs

Input trees:

- `E:\Workspaces\FO4\projects\HeadMorphExtensionPOC` (HME)
- `E:\Workspaces\FO4\projects\LooksMenuFaceMorphLab` (LMML)

FERF targets FO4 OG `1.10.163` and AE `1.11.240`. Both legacy projects are
primarily AE `1.11.221` or OG `1.10.163` evidence. No address in this document
is a FERF AE `1.11.240` address.

Classification used below:

- **REUSE** — mechanism can be adopted with interface/porting changes.
- **ADAPT** — useful mechanism, but needs material redesign for FERF.
- **REWRITE** — do not port the implementation; reimplement from evidence.
- **REFERENCE_ONLY** — design/evidence value only.
- **EXCLUDE** — do not use.

These are technical classifications, not license grants. Neither project has a
license file; see the license sections.

## 2. HeadMorphExtensionPOC

### 2.1 Revision and worktree state

HEAD: `8bbc0b9` (`fix: resolve FO4 workspace roots`). Worktree is dirty:

- `README.md` modified.
- `configs/VRoidHuman.json` deleted.
- `mod.json` staged deletion; `mod.json` is absent on disk.
- `xmake.lua` modified.
- `config/VRoidHuman.json` untracked.

The project is workspace-owned and has no remote (`mod.json:10-15`). The
on-disk source is audited; HEAD-only metadata is cited from `git show`.

### 2.2 Architecture

HME has two completely different paths:

1. **OG 1.10.163 — native slider injection.** It injects a
   `BGSCharacterMorph::Slider` into the race's `morphSliders`, sets the NPC's
   `morphSliderValues`, and calls `Reset3D` (`src/main.cpp:206-314`). This
   uses the engine's native slider/FaceGen rebuild path.
2. **AE 1.11.221 — FaceGen dispatch observation plus direct dynamic-vertex
   writes.** It hooks the native `ApplyMorphs` all/single call sites, observes
   dispatch arguments, and after the native call writes an external
   `FRTRI003` delta into the head's `BSDynamicTriShape` buffer
   (`src/main.cpp:328-429`, `:451-480`).

The AE path is the head-extension experiment; the OG path is a separate
native-slider experiment.

### 2.3 Findings

#### Extra TRI morph parsing

`LoadFrTri003` reads the header and counts (`src/FrTri003.cpp:86-106`), skips
the base vertex, index, UV, and second-index blocks (`:108-116`), then parses
each name/scale/int16-delta record (`:121-209`). It is stricter than TRIEMF's
parser:

- requires the parsed count to equal the header count,
- requires unique morph names,
- requires zero trailing bytes
  (`src/FrTri003.cpp:211-221`).

It stores a full `std::vector<FrTri003Delta>` for every morph
(`src/FrTri003.h:19-25`, `src/FrTri003.cpp:156-177`). It is not sparse; the
only sparse-related output is the diagnostic `nonZeroDeltaVertices` count
(`:179-204`).

Classification: **ADAPT**. The strict integrity checks are worth keeping; the
delta storage should become sparse or index-mapped for FERF.

#### FaceGen observation hook

The AE hooks replace the CALLs at `0x6E89CB` (all) and `0x6E8A52` (single)
with wrappers, after verifying that each CALL points at `ApplyMorphs` at
`0x6E6670` (`src/main.cpp:431-480`). The wrappers:

- call the native `ApplyMorphs` directly via `REL::Offset`
  (`src/main.cpp:399-429`),
- log dispatch index/weight information (`src/main.cpp:136-172`),
- apply the external delta after the native call
  (`src/main.cpp:410-411`, `:426-427`).

Observation is therefore at the FaceGen dispatch boundary, not at an actor or
head-part update boundary. It does not identify the actor, race, head part, or
generation.

Classification: **REUSE** (mechanism) for AE `1.11.221`; **REWRITE** the
identity and lifecycle around it. The wrappers call `ApplyMorphs` directly,
which bypasses any other plugin that hooked the `ApplyMorphs` function entry;
that is a load-order compatibility risk.

#### External delta application

`ApplyExternalMorph` (`src/main.cpp:328-397`) requires:

- a configured head by vertex/triangle count and FOD/FMD presence
  (`:101-110`, `:331`),
- a morph whose delta count equals `numVertices` (`:335-338`),
- a `BSFaceGenBaseMorphExtraData` ("FOD") with matching `vertexCount`
  (`:340-347`),
- a `BSDynamicTriShape` with a dynamic buffer and stride >= 6
  (`:349-366`).

It then locks the dynamic shape and writes:

```text
morphed = FOD.vertexData[i] + delta[i] * weight
```

to the dynamic vertex buffer (`src/main.cpp:368-380`). It increments
`frameCount` (`:381`) and logs `rendererRefresh=deferred` (`:387`).

Critical point: the source of `current` is `fod->vertexData[i]`
(`src/main.cpp:372`), not the dynamic buffer that the native `ApplyMorphs`
just wrote. Unless the engine updates FOD to the post-morph result (not
established here), this overwrites the native FaceGen result with
`base + external delta`. That contradicts the README's “append after the
native call” wording (`README.md:11-14`) and would erase other native FaceGen
morphs. This is the highest-risk HME finding and requires runtime proof.

The write is also performed after every matching dispatch, including both the
all and single paths (`src/main.cpp:410-411`, `:426-427`). A head with many
expression dispatches can be fully rewritten many times per frame. There is no
debounce or “once per generation” guard.

Classification: **REWRITE**. FERF needs a base snapshot plus sparse delta
composition, one apply per generation/frame, and explicit ownership of the
native result.

#### Identity and multi-actor behavior

`IsConfiguredHead` matches only `numVertices == targetVertexCount`,
`numTriangles == targetTriangleCount`, and FOD/FMD presence
(`src/main.cpp:101-110`). It does not check:

- race, actor, or head part,
- NIF/TRI path,
- vertex order, UVs, or triangle signature,
- a per-actor configuration.

The external morph is a single global configuration
(`src/Config.h:9-18`, `config/VRoidHuman.json:1-10`). Every matching head
shape, including NPCs, gets the same index/weight. There is no per-actor map.

Classification: **REWRITE** identity; **EXCLUDE** global multi-actor
application.

#### Idempotence and rebuild

The formula is idempotent with respect to the external delta if FOD is an
immutable base: each application recomputes from FOD, not from the previous
dynamic buffer. But because it does not include the native morph result, the
formula is not a correct “base + native + extra” composition. On a head
rebuild, the new `BSTriShape*` is passed to the dispatch wrapper; there is no
cached pointer, so a stale pointer is less likely than in TRIEMF. There is
also no generation or explicit rebuild detection.

Classification: **REWRITE** for a correct idempotent composition.

#### Sparse delta

The parser stores a full vector per morph and the apply loop visits every
vertex (`src/FrTri003.cpp:156-177`, `src/main.cpp:369-380`). There is no
sparse index table. The diagnostic count of non-zero vertices
(`src/FrTri003.cpp:199-200`) shows that sparse data exists in the source TRI,
but it is not used.

Classification: **REWRITE** to a sparse/indexed representation.

#### Normals and tangents

HME writes only positions. It does not recompute or update normals,
bitangents, or tangents, and it does not call a renderer refresh. The README
explicitly says normals/tangents are pending (`README.md:18-20`, `:67-68`).

Classification: **EXCLUDE** as a complete solution; **REFERENCE_ONLY** for
the position-write boundary.

#### Render submission

HME increments `BSDynamicTriShape::frameCount` (`src/main.cpp:381`) and does
not call `BSFaceGenManager::ApplyDynamicData`, `UpdateSubresource`, or any
other upload. It relies on the game's later render lifecycle. Whether
`frameCount` alone causes the GPU buffer to update is `UNKNOWN`; no runtime
evidence is present.

Classification: **REFERENCE_ONLY**; FERF must prove the upload path.

#### 176+ experiment

The development config selects external morph index `177`
(`config/VRoidHuman.json:6-8`) and probes `175, 176, 177, 254, 255`
(`:9`). The parser can read those records, and the AE path can write the 177
delta directly. This is file-level plus build-level evidence; the README says
in-game acceptance is still pending (`README.md:52-68`).

HME does not test whether the native `176..254` secondary table is populated;
it bypasses the question by applying the delta itself. It also does not test
whether the native path applies 177 simultaneously, which could double-apply.

Classification: **REFERENCE_ONLY** for FERF's 176+ experiment design.

#### OG native-slider path

`ApplyNativeMorphToPlayer` is OG-only (`src/main.cpp:259-264`). It:

- finds or injects a race slider with a CRC32-derived ID and
  `morphNames[2]` (`:206-257`),
- writes the value into `npc->morphSliderValues` (`:295-300`),
- calls `Set3DUpdateFlag(kFace|kHead)` and `Reset3D(true, 0, true, 0)`
  (`:302-304`).

This is a native rebuild path, not a direct vertex write. It mutates race and
NPC game data and forces a full 3D reset. It is scheduled only on load events
(`:533-545`). It is useful evidence that OG can consume injected
`BGSCharacterMorph::Slider` entries, but it does not establish which
`morphNames` slot the engine uses or whether the injected name survives
preset/save operations.

Classification: **REFERENCE_ONLY**. FERF-01 explicitly excludes TESNPC morph
slider writes; this could be a future OG-only fallback, not an AE 1.11.240
solution.

#### Build and staging mismatch

`xmake.lua:41` installs `config/*.json`, but the `after_build` staging loop
copies `configs/*.json` (`xmake.lua:70`). The worktree has `config/` and no
`configs/` directory, so the `after_build` staging path copies no
configuration; an explicit `xmake install` would use the other rule.
The README says the config is installed into
`Data/F4SE/Plugins/HeadMorphExtensionPOC/configs` (`README.md:23-27`), but the
current build path does not do that.

The README also claims a 665,600-byte DLL with SHA-256
`655FCEC53F9D21CDC22C101C5ECE33F40BDEA543ECCEDCC6F1CA7D28D9430710`
(`README.md:43-48`). The on-disk DLL is 680,448 bytes with SHA-256
`b3031da6b4d2b0533131ef7e82785fb9221b7407efd2bdd739dfd8b30f33e04a`
(measured 2026-12-10). The current artifact is not the artifact described by
the README; its source/config provenance is `UNKNOWN`.

### 2.4 HME hook compatibility inventory

| Seam | Runtime | Address / basis | Form | Validation | Transactionality | FERF note |
| --- | --- | --- | --- | --- | --- | --- |
| FaceGen `ApplyMorphs` all call | AE 1.11.221 | `0x6E89CB` -> `0x6E6670` | `write_call<5>` | E8 + rel32 target (`src/main.cpp:431-449`) | both verified before writes; no rollback | re-derive for 1.11.240 |
| FaceGen `ApplyMorphs` single call | AE 1.11.221 | `0x6E8A52` -> `0x6E6670` | `write_call<5>` | same | same | same |
| OG native slider | OG 1.10.163 | game data, no code hook | race/NPC mutation | none | no rollback; `Reset3D` rebuild | reference only |
| Model/head identification | both | vertex/triangle counts + FOD/FMD | data predicate | weak | n/a | **REWRITE** |

The install flag is set only after both writes
(`src/main.cpp:472-474`), but the wrappers do not check it. A partial install
would still run the wrapper for the seam that was written. `g_hookAttempted`
is a one-shot (`:453`), so a failed verification is permanent.

### 2.5 HME classification

| Mechanism | Class | Rationale |
| --- | --- | --- |
| `FRTRI003` parser | **ADAPT** | Strict integrity checks; add sparse storage and live-topology validation. |
| `ApplyMorphs` CALL hook | **REUSE** (mechanism) | Correct seam; addresses are AE 1.11.221-only. |
| Dispatch observation | **REFERENCE_ONLY** | Diagnostic; not a lifecycle API. |
| Direct external delta write | **REWRITE** | Overwrites native output; no normals/tangents; per-dispatch cost. |
| FOD-based idempotent formula | **ADAPT** | Right idea, but must include the native result. |
| Topology-only identity | **REWRITE** | Needs actor/race/head-part/generation identity. |
| OG native slider injection | **REFERENCE_ONLY** | Native engine path; mutates game data; OG-only. |
| 177 experiment | **REFERENCE_ONLY** | File/build evidence only; runtime unverified. |
| Config/staging layout | **EXCLUDE** | Current build does not copy the config. |

### 2.6 HME license

No `LICENSE`, `COPYING`, or license text exists in the tree. `mod.json` marks
the source as `workspace-owned` with no repository (`mod.json:10-15`). The
xmake target lists the author as `Codex` (`xmake.lua:28-33`). Default
copyright applies; do not copy HME source into FERF. CommonLibF4 and
`nlohmann_json` are external dependencies with their own licenses, not
vendored in this project.

## 3. LooksMenuFaceMorphLab

### 3.1 Revision and worktree restructure

HEAD: `e36b86b` (`Checkpoint current local state`). Worktree is heavily
restructured:

- HEAD tracks `cpp/f4ee/*` and `cpp/jsoncpp/*`.
- The worktree has deleted `cpp/` and added an untracked `src/` copy plus
  `docs/`, `CMakeLists.txt`, and `vendor/`.
- `mod.json` is staged for deletion.
- `data/F4SE/Plugins/f4ee.dll` and the LooksMenu SWFs are modified.

The on-disk `src/` is the audited code. For five key files, `git hash-object
src/<file>` equals `git rev-parse HEAD:cpp/f4ee/<file>`:
`Morpher.cpp`, `Morpher.h`, `BodyMorphInterface.cpp`,
`BodyMorphInterface.h`, and `main.cpp`. The rest of the tree is assumed to be
the same snapshot, but was not exhaustively hashed.

This is an old F4EE/LooksMenu fork, not a small head-morph lab. `CMakeLists.txt`
resolves the raw `runtime-1.10.163` F4SE profile (`CMakeLists.txt:28-35`) and
defines `RUNTIME_VERSION_1_10_163` (`:68`). `F4SEPlugin_Query` rejects every
other runtime with a modal error (`src/main.cpp:372-388`). It therefore
**cannot** run on AE `1.11.240`; anything reused from it must be independently
ported.

### 3.2 Architecture

The plugin is F4EE with body morphs, BodyGen, overlays, tints, and LooksMenu
presets. Its relevant morph path is:

1. `BodyMorphProcessor` observes the model database and tags child shapes that
   have a `BODYTRI` extra data with `MORPH_FILE`/`MORPH_SHAPE`
   (`src/BodyMorphInterface.cpp:1222-1273`).
2. `GetTrishapeMap` parses a body morph TRI (`TRI\0` or `TRIP`) and caches
   sparse deltas by shape and morph name
   (`src/BodyMorphInterface.cpp:130-310`).
3. `ApplyMorphsToShape` clones the shape's `BSGeometryData`, applies the
   actor's sparse morph values, recomputes normals/tangents, and swaps the
   cloned data into the shape
   (`src/BodyMorphInterface.cpp:548-639`).
4. `F4EEBodyGenUpdate` detaches morphable armor and calls
   `UpdateEquipment` to force a rebuild when values change
   (`src/BodyMorphInterface.cpp:482-543`).

There is no FaceGen animation observation, no `BSFaceGenAnimationData`, no
`ApplyMorphs` hook, and no head-specific path in this code.

### 3.3 Findings

#### Extra TRI morph parsing (body formats, not FRTRI003)

`GetTrishapeMap` accepts two formats:

- `TRI\0`: full-precision deltas, `UInt32` vertex index + `NiPoint3`
  (`src/BodyMorphInterface.cpp:156-171`, `:252-264`).
- `TRIP`: packed deltas, `float` multiplier + `UInt16` vertex index +
  `int16 x/y/z` (`:164-171`, `:265-282`).

The sparse delta types are `TriShapeVertexDelta` (index + `NiPoint3`) and
`TriShapePackedVertexDelta` (index + three `SInt16`) in
`src/BodyMorphInterface.h:34-48`. `ApplyMorph` iterates only the listed
vertices and bounds-checks each index
(`src/BodyMorphInterface.cpp:49-104`).

This is a body TRI format, not the head `FRTRI003` format. It has no
`FRTRI003` signature, no 54/176 expression slots, and no head-part naming.

Classification: **REFERENCE_ONLY** for the file format;
**REUSE** (mechanism) for the sparse delta model and bounds-checked apply
loop.

#### Sparse delta

The sparse representation is the strongest reusable part of LMML:

- parser stores only the deltas present in the file
  (`src/BodyMorphInterface.cpp:252-282`),
- apply loop visits only those deltas and rejects out-of-range indices
  (`:49-104`),
- `BodyMorphMap` keys by morph name and `TriShapeMap` keys by shape name
  (`src/BodyMorphInterface.h:76-101`).

The parser's robustness is weak: it does not check `binaryStream.Read` return
values for most fields, and a truncated file can desync the read pointer
(`src/BodyMorphInterface.cpp:158-284`). FERF should keep the sparse model but
add strict bounds/EOF checks.

Classification: **REUSE** for the data model; **REWRITE** for the parser
robustness.

#### BodyMorphInterface / Morpher

`MorphApplicator` reads the full vertex block, converts positions/normals/UVs
to typed vectors, calls the morph callback, recomputes normals and tangent
space, and writes the block back
(`src/Morpher.cpp:13-119`). It supports both full-precision and half-precision
vertices and writes packed 8-bit normals/tangents.

`RecalcNormals` builds face normals, optionally merges coincident-vertex
normals with a 60-degree threshold, and writes a coordinate-transformed
normal (`src/Morpher.cpp:121-175`). `CalcTangentSpace` builds tangent and
bitangent vectors from UV derivatives, orthogonalizes them, and writes packed
tangents (`:177-255`).

This is a real normal/tangent recomputation path, but it is old-ABI and has
several hazards:

- `triangles` may be null; there is no check before
  `RecalcNormals`/`CalcTangentSpace` (`src/Morpher.cpp:65-71`).
- `rawUV` is empty when the shape has no UV flag, but `CalcTangentSpace`
  indexes it unconditionally (`:23-24`, `:196-198`).
- `rawBitangents` is empty when the shape has no normals, but the writer
  always writes a bitangent component (`:26-31`, `:84`, `:92`).
- The coordinate transform in `RecalcNormals` (`-0.1`, `0.1`, y/z swap)
  and the 60-degree smoothing threshold are unexplained magic constants
  (`:130-133`, `:158`).
- `CalcTangentSpace` replaces the standard reciprocal determinant with
  `sign(det)` (`:212-216`); direction is preserved but handedness/scale need
  validation.

Classification: **ADAPT** the normal/tangent math after adding flag guards;
**REFERENCE_ONLY** for the exact magic constants.

#### Geometry cloning

`ApplyMorphsToShape` refuses `BSDynamicTriShape` outright
(`src/BodyMorphInterface.cpp:549-554`). This is critical: a FaceGen head is a
dynamic shape, so this system cannot morph heads at all.

For static shapes it clones the full vertex block via the render manager:

```text
CreateBSGeometryData(blockSize, vertexData->vertexBlock, vertexDesc,
                     baseData->triangleData)
```

(`src/BodyMorphInterface.cpp:601-608`). `MorphApplicator` then reads and
writes the clone (`:610-628`), and the clone is assigned to
`geometry->geometryData` (`:631`). The old `baseData` refcount is manually
decremented if greater than 2 (`:633-635`).

This is “clone the current block, edit CPU data, swap geometryData.” It is
not a head-compatible path. The clone reuses `triangleData` rather than
deep-copying it. The manual refcount adjustment is a red flag.

The success path still returns `false` (`src/BodyMorphInterface.cpp:638`), so
the return value is not a success signal; `ApplyMorphsToShapes` ignores it and
returns true (`:641-669`).

Classification: **REFERENCE_ONLY** for the clone/swap idea;
**EXCLUDE** for dynamic FaceGen heads.

#### Idempotent rebuild

The clone source is the current `geometry->geometryData`
(`src/BodyMorphInterface.cpp:585`, `:604`), not an immutable base snapshot.
If `ApplyMorphsToShape` is called twice on the same already-morphed geometry,
the second call reads the morphed block and adds the deltas again. The code
relies on `F4EEBodyGenUpdate` detaching armor and forcing
`UpdateEquipment`/regeneration to avoid compounding
(`src/BodyMorphInterface.cpp:488-543`, `:671-679`). That is a rebuild
workaround, not idempotent composition.

Classification: **REWRITE**. FERF should store a base snapshot and recompose
from it per generation.

#### Render submission

There is no `UpdateSubresource` or explicit GPU upload in this tree. The only
render-manager call is `CreateBSGeometryData` at clone time
(`src/BodyMorphInterface.cpp:604`). The code then edits the clone's CPU block
and assigns `geometryData` (`:610-631`). Whether `CreateBSGeometryData`
uploads immediately or lazily is `UNKNOWN`; if it uploads immediately, the
post-creation CPU edits may not reach the GPU without another update. The
armor detach/rebuild path is the reliable regeneration path.

Classification: **REFERENCE_ONLY**. FERF must prove the upload seam.

#### FaceGen observation hooks

There are none. The hooks are model-load (`BodyMorphProcessor`) and armor
attachment (`InstallArmorAddon`), not FaceGen animation:

- model processor replacement and chaining
  (`src/BodyMorphInterface.cpp:1222-1273`),
- armor attach hook and post-attach morph application
  (`src/main.cpp:509-522`, `:626-661`).

A case-insensitive search of `src/` for `FRTRI003`, `BSFaceGenAnimationData`,
and `ApplyMorphs` returns no matches. `FaceGen` appears only in tint-texture
globals and a skin comment (`src/main.cpp:487-488`,
`src/SkinInterface.cpp:96`). `176` appears only inside `half.hpp`
(`src/half.hpp:832`).

Classification: **EXCLUDE** as FaceGen evidence.

#### 176+ experiments

There are no 176+ experiments, no head TRI parser, and no head morph path in
this tree. The only “176” match is a floating-point constant table in
`src/half.hpp:832`. The TRI parser is body-only (`TRI\0`/`TRIP`), and
`ApplyMorphsToShape` rejects dynamic shapes
(`src/BodyMorphInterface.cpp:549-554`).

This directly limits the claim in TRIEMF's research that LMML proves the
“read extra TRI -> clone geometry -> apply delta -> recompute normal/tangent”
algorithm for heads (`TRIEMF docs/头部额外形态原生POC评估.md:101-104`). The
generic algorithm is present, but it is body-only, static-shape-only, and has
the idempotence/upload caveats above. It is not evidence that 176+ head
morphs work.

Classification: **REFERENCE_ONLY** for the generic algorithm;
**EXCLUDE** as 176+/head evidence.

#### Per-actor morph values

This is a good multi-actor pattern:

- `m_morphMap[2]` keyed by actor form ID (`src/BodyMorphInterface.h:250-260`),
- `GetMorphMap` returns the per-actor map (`:694-704`),
- `SetMorph` creates/erases per-actor entries (`:706-728`),
- `MorphValueMap`/`UserValues` store keyword-specific values
  (`:837-947`),
- `CloneMorphs` intentionally shallow-copies (`:807-823`),
- serialization resolves form IDs and pushes rebuilds
  (`:1138-1211`).

The key is a form ID without a generation. Form ID recycling is a theoretical
risk; the game normally keeps actor form IDs stable. For FERF, use an actor
handle plus generation and validate the actor still exists.

Classification: **ADAPT**.

#### Lifecycle and rebuild

`ActorUpdateManager` listens to `TESObjectLoadedEvent`,
`TESInitScriptEvent`, and `TESLoadGameEvent`, queues pending actors during
load, and flushes updates (`src/ActorUpdateManager.cpp:21-74`, `:107-166`).
`UpdateMorphs` schedules `F4EEBodyGenUpdate`, which detaches morphable armor
and calls `UpdateEquipment` (`src/BodyMorphInterface.cpp:482-543`,
`:671-679`). This is a working per-actor rebuild pattern, but it is heavy and
armor-specific. It does not address FaceGen head regeneration.

`ApplyMorphsToShapes` also sleeps one microsecond before scanning
(`src/BodyMorphInterface.cpp:648`). That is a timing workaround, not a
synchronization primitive.

Classification: **REFERENCE_ONLY** for the event/queue structure;
**EXCLUDE** the armor detach for head work.

### 3.4 LMML hook compatibility inventory

LMML is an OG `1.10.163` raw-F4SE plugin. It hard-fails other runtimes
(`src/main.cpp:372-388`). Its hooks use `RelocAddr`/`RelocPtr` absolute
addresses and 5/6-byte branch trampolines (`src/main.cpp:477-492`,
`:614-752`):

| Seam | Address / basis | Form | Validation | Transactionality | FERF note |
| --- | --- | --- | --- | --- | --- |
| Armor attach | `0x1BECB0 + 0xC27` | Xbyak 5-byte branch | none | no rollback | OG-only; reference |
| Hair-color material | `0x28201D0` | 6-byte branch | none | no rollback | unrelated |
| Hair-color LUT | `0x68BFC0 + 0x24A` | 6-byte branch | none | no rollback | unrelated |
| Eyebrow LUT path | `0x689BB0 + 0xDED` | 6-byte branch | none | no rollback | unrelated |
| Tint target size | `0x1D30E90` | 5-byte branch | none | no rollback | unrelated |
| Model processor | `g_TESProcessor` replacement | C++ processor chain | none | chains old processor | useful pattern |

There is no FaceGen `ApplyMorphs` hook. The branch writes are not guarded by
byte or CALL-target validation. The plugin creates both trampolines up front
and fails hard if allocation fails (`src/main.cpp:614-624`), but individual
hooks are not rolled back on failure. The query gate prevents AE execution
entirely.

### 3.5 LMML classification

| Mechanism | Class | Rationale |
| --- | --- | --- |
| Sparse delta data model | **REUSE** | Index + delta is the right shape for extra morphs. |
| Body `TRI\0`/`TRIP` parser | **REFERENCE_ONLY** | Wrong format for FRTRI003; weak error handling. |
| Sparse apply loop | **REUSE** | Bounds-checked per-vertex application. |
| Normal/tangent recompute | **ADAPT** | Useful math; add flag guards and validate constants. |
| Geometry clone + `geometryData` swap | **REFERENCE_ONLY** | Static shapes only; upload semantics unknown. |
| Per-actor morph map | **ADAPT** | Good isolation pattern; add generation. |
| Model processor `BODYTRI` tagging | **REFERENCE_ONLY** | Asset pipeline, not FaceGen. |
| Armor detach/rebuild | **REFERENCE_ONLY** | Heavy; armor-specific. |
| FaceGen/176+ head code | **EXCLUDE** | None exists. |
| OG hard-coded hooks | **EXCLUDE** | Not portable to AE 1.11.240. |

### 3.6 LMML license

No `LICENSE` or `COPYING` file exists. `mod.json` (HEAD) says this is a clean
project from `F4SEPlugins` / `Expired6978` and that the original reference is
in `references/F4SEPlugins-Original/` (`mod.json:27`). `src/f4ee.rc` carries
`Copyright (C) 2016` and `ProductName = F4EE` (`src/f4ee.rc:67-69`). No
license text is present, so the upstream license is `UNKNOWN`. Do not copy
this code into FERF until the upstream license is identified and complied
with. `vendor/jsoncpp` and other third-party files need their own license
audit.

## 4. Cross-project capability matrix

| Capability | TRIEMF | HME | LMML | FERF-01 decision |
| --- | --- | --- | --- | --- |
| FRTRI003 head parser | yes, discovery-only | yes, full-vector | no | **ADAPT** HME strictness + sparse |
| FaceGen `ApplyMorphs` hook | AE 1.11.221 + OG | AE 1.11.221 | no | **REUSE** mechanism; re-derive 1.11.240 |
| Extra delta application | native weights only | direct dynamic write | body clone | **REWRITE** |
| Sparse delta | no | no | yes | **REUSE** LMML model |
| Geometry clone | dead branch | no | yes | **REFERENCE_ONLY** |
| Idempotent composition | no | base-FOD, but overwrites native | no (clone current) | **REWRITE** |
| Normal/tangent | no | no | yes | **ADAPT** LMML |
| Render submission | engine-owned | `frameCount` deferred | `geometryData` swap | **REWRITE/validate** |
| 176+ evidence | static docs | 177 file/build only | none | **OWN EXPERIMENT** |
| Multi-actor isolation | no | no | per-actor values | **ADAPT** LMML pattern |
| License clear | no | no | no | **NO CODE COPY** |

### 4.1 Documentation claims vs code evidence

| Claim | Documentation evidence | Code evidence | Assessment |
| --- | --- | --- | --- |
| HME appends the external delta after the native `ApplyMorphs` result | `HME README.md:11-14` | The write recomputes from `FOD.vertexData`, not the post-call dynamic buffer (`HME src/main.cpp:372-380`) | **likely overwrites native output**; runtime proof required |
| HME is a read-only extension-table/FaceGen observation POC | `TRIEMF docs/头部额外形态原生POC评估.md:141-143` | HME has a dynamic-vertex write path and an OG native-slider write path (`HME src/main.cpp:206-397`) | **stale/partial**; not read-only |
| HME config is staged into the runtime config directory | `HME README.md:23-27` | `xmake.lua:41` installs `config/*.json`, but `after_build` copies `configs/*.json` (`xmake.lua:70`); only `config/` exists | **after_build staging is broken** |
| HME's documented DLL hash/size identifies the current build | `HME README.md:43-48` | On-disk DLL is 680,448 bytes, SHA-256 `b303...e04a`; README says 665,600 / `655F...0710` | **artifact does not match documentation** |
| LMML proves the head extra-morph algorithm | `TRIEMF docs/头部额外形态原生POC评估.md:101-104` | LMML parses body `TRI\0`/`TRIP`, refuses `BSDynamicTriShape`, and has no FRTRI003/176 code (`LMML src/BodyMorphInterface.cpp:152-284`, `:549-554`) | **only a generic body-morph reference** |
| LMML is a clean, buildable migration snapshot | `LMML docs/cpp-build.md:1-8`, `mod.json:11-22` | `src/` is untracked and `cpp/` is deleted in the worktree; five key files hash-match HEAD, full tree not verified | **restructure is uncommitted** |

## 5. FERF recommendations

1. Take the FaceGen `ApplyMorphs` call-site seam from TRIEMF/HME, but
   re-derive the 1.11.240 addresses and validate every CALL target.
2. Take the sparse delta data model from LMML, not its body TRI parser.
3. Take HME's strict `FRTRI003` integrity checks and add live-topology
   validation (vertex order, UV hash, triangle signature, FMD names).
4. Do not adopt HME's direct dynamic write as-is. It overwrites the native
   result unless FOD is proven to be the post-morph state, and it has no
   normals/tangents or upload proof.
5. Do not adopt LMML's clone-current-geometry pattern without a base snapshot
   and a generation. It is not idempotent by construction.
6. Keep a per-actor/per-target state map with actor handle + generation,
   shape identity, material identity, and armed/disarmed state.
7. Make installation transactional and fail-closed; do not set a permanent
   “attempted” flag before all seams are verified.
8. Treat all three projects as unlicensed reference material. Do not copy
   source; reimplement from evidence.

## 6. Explicit UNKNOWNs

### HME

- Whether `FOD.vertexData` is an immutable base or is updated to the native
  post-morph result. This determines whether the external write erases native
  FaceGen output.
- Whether writing the dynamic buffer plus `frameCount` actually reaches the
  GPU without `ApplyDynamicData` or another renderer refresh.
- Whether `dynamicDataSize` is bytes or an element count; the capacity check
  assumes bytes.
- Whether the injected native slider's `morphNames[1]` is the slot the OG
  engine uses for lookup.
- Whether HME was ever run in-game with the current config/DLL; the README
  only claims a build, and the artifact hash does not match.
- Whether the 177 delta is also applied by the native secondary table in the
  target runtime, causing double application.
- Whether the current `config/` layout is staged correctly; `after_build`
  still reads `configs/`.

### LMML

- Whether the entire untracked `src/` tree is byte-identical to HEAD
  `cpp/f4ee/`; five key files were verified, not all.
- Whether repeated `ApplyMorphsToShape` calls compound deltas when the game
  does not regenerate the shape between calls.
- Whether `CreateBSGeometryData` uploads immediately; if so, post-creation
  CPU edits may not reach the GPU.
- Whether the normal/tangent coordinate transforms and 60-degree smoothing
  match FO4's native shading.
- Whether `rawUV`/`rawBitangents` empty-flag cases can crash on real shapes.
- Whether `g_bParallelShapes` is safe with `CreateBSGeometryData` and the
  model/render manager; it defaults off (`src/main.cpp:65`).
- Whether the upstream `F4SEPlugins/Expired6978` license permits any reuse.
- Whether the current CMake build works; no build was run.

### Cross-project

- Whether any of the three projects has runtime evidence for the exact
  scenario FERF needs (AE 1.11.240 head morph, LooksMenu rebuild, save reload,
  multiple actors). None of the inputs contains such evidence for 1.11.240.
