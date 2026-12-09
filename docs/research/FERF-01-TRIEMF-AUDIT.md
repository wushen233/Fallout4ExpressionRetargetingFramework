# FERF-01 — TRIEyeMovementFramework Audit

Status: read-only static audit, 2026-12-10. No build was run and no game
runtime was exercised for this document. Statements below distinguish source
evidence, documentation claims, and inference.

## 1. Scope and inputs

Input tree: `E:\Workspaces\FO4\projects\TRIEyeMovementFramework`.

Audited files on disk:

- `src/main.cpp` (12,805 lines)
- `src/Config.cpp` and `src/Config.h`
- `src/RuntimeProfile.h`, `src/pch.h`
- `docs/原生FaceGen眼部TRI桥接.md`
- `docs/头部形态键176边界取证.md`
- `docs/头部额外形态原生POC评估.md`
- `docs/版本兼容审计.md`
- `docs/独立种族接入指南.md`
- HEAD-only copies of the deleted `src/compat/*.h` headers

The worktree is on branch `codex/workspace-root-resolution`, HEAD
`1effc42ae0f9fccea576c1d522cac442cbc3130d`. `git status` is dirty:

| Path | State | Effect on this audit |
| --- | --- | --- |
| `README.md` | modified | config/build wording changed; runtime scope unchanged |
| `configs/Shinano.json`, `configs/VRoidHuman.json` | deleted | profiles moved to untracked `config/` |
| `data/F4SE/Plugins/TRIEyeMovementFramework.dll` | modified (1,777,152 -> 1,782,784 bytes) | current DLL is not the HEAD artifact |
| `docs/版本兼容审计.md` | modified | only the MO2-sync sentence changed |
| `mod.json` | staged deletion | metadata absent from the worktree |
| `src/compat/BSFaceGenAnimationData.h` | deleted in worktree | local layout copy removed |
| `src/compat/BSFaceGenNiNode.h` | deleted in worktree | local layout copy removed |
| `src/pch.h` | modified | compat-header includes removed |
| `xmake.lua` | modified | workspace-root resolver, Xbyak path, `config/` install path |
| `config/`, `scripts/resolve-*` | untracked | new source layout |

Concrete worktree deltas:

- `git diff src/pch.h` removes the `compat/BSFaceGenAnimationData.h` and
  `compat/BSFaceGenNiNode.h` includes; both local headers are deleted.
- `git diff xmake.lua` adds `scripts/resolve-workspace-root.lua`, resolves
  Xbyak from `vendor/cpp/f4se-sdk/profiles/runtime-1.10.163`, and changes the
  install glob from `configs/*.json` to `config/*.json`.
- `git diff README.md` changes the config examples from `configs/` to
  `config/` and replaces the direct `xmake build` instructions with the
  workspace `build-cpp.ps1` entry.
- `git diff docs/版本兼容审计.md` changes only the MO2-sync sentence.
- `git diff --stat` shows the DLL binary changed from 1,777,152 to 1,782,784
  bytes; no source-to-DLL hash is recorded.

The deleted compat headers were local copies of engine layouts. The pinned
CommonLibF4 profile currently exposes full `RE::BSFaceGenAnimationData` and
`RE::BSFaceGenNiNode` definitions with the same asserted sizes (`0x2E8` and
`0x190`), so the deletion is consistent with the profile change. This audit did
not build the worktree, so current-tree compilation is `UNKNOWN`.

Runtime target mismatch: TRIEMF accepts exactly OG `1.10.163` and AE
`1.11.221` (`src/main.cpp:20-45`, `README.md:8-11`). FERF targets OG
`1.10.163` and AE `1.11.240`. No TRIEMF RVA in this document is a FERF AE
address; all AE addresses below are 1.11.221-only evidence.

## 2. Executive summary

- The current production path is player-only. It keeps one global eye target
  pointer, one material pointer, one coordinate pair, and one driver-state
  struct. NPCs and multiple simultaneously visible actors are not supported.
- `StageNativeEyeFaceGenMorphs` does not stage anything. It only checks the
  global target pointer and logs; the weights actually applied are recomputed
  inside the native dispatcher hook.
- The old FaceExpression/expression-mirror writer is unreachable: an
  unconditional `return` precedes the legacy block, and
  `WriteEyeCoordMorphsImmediate` has no callers. `ClearFaceEyeMorphs` is still
  live and still writes native `speechExpression[50..53]` and
  `finalExpression[50..53]`.
- The config path is not fail-closed. A blocked actor skips target updates but
  leaves the last native target/material pointers and cached coordinate armed;
  the native dispatcher hook can therefore keep applying the old eye morph.
  The blocked path also calls `ClearFaceEyeMorphs` on every 16 ms probe,
  forcing `dirty`/`forceUpdate` continuously.
- Hook installation validates the original CALL target before writing, but is
  not transactional. There is no rollback, no exception handling, and a
  partial install is not rejected by the hook wrappers.
- The 54-entry append capacity is asserted by a source comment, not
  independently verified here. The single dispatcher correctly disables
  append.
- Parsed `FRTRI003` data is used for target discovery, not for the applied
  deformation. The native FaceGen/FMD data supplies the deformation. The
  parser checks vertex counts and four names, but does not compare vertex
  order, UVs, triangles, or FMD names against the live mesh.
- TRIEMF's AE 1.11.221 addresses cannot be reused for FERF's 1.11.240 target.

## 3. Production data flow

Static path, with the main seams:

1. `LogPlayerProbe` runs on an F4SE task every 16 ms
   (`src/main.cpp:12579-12604`) and only queries the player
   (`src/main.cpp:12450-12571`).
2. `Config::IsActorEnabled(player)` selects one global profile
   (`src/main.cpp:12537`, `src/Config.cpp:427-495`).
3. `UpdateDrivenEyeNode` finds one auto-detected eye shape
   (`src/main.cpp:10149-10179`) and stores it in
   `g_drivenEyeShapePtr` (`src/main.cpp:389`, `:10177-10179`).
4. The probe's coordinate is dead-zoned and packed into
   `g_faceEyeMorphDriverCoordPacked`
   (`src/main.cpp:1125-1136`, `:10396-10438`).
5. The native FaceGen `ApplyMorphs` call sites are replaced
   (`src/main.cpp:3719-3803`). The wrappers rewrite the engine's
   index/weight arrays for TRI slots 50..53 and then call the native
   `ApplyMorphs` (`src/main.cpp:1346-1484`).
6. Eye-material UV hooks and the `GetRenderPasses` vtable hook suppress the
   iris UV slide (`src/main.cpp:7283-7742`, `:7787-7973`, `:9406-9498`).

The probe thread itself does not call `ApplyMorphs`; the engine owns timing.
That part of the documentation is consistent with the code.

## 4. Findings

### 4.1 One global driven shape: `g_drivenEyeShapePtr`

`g_drivenEyeShapePtr` is declared as a single atomic `uintptr_t`
(`src/main.cpp:389`). It holds the `BSTriShape*` of the one auto-detected eye
shape.

- Set: `src/main.cpp:10177-10179`.
- Cleared when the target disappears: `src/main.cpp:10169-10175`.
- Used to gate argument rewriting: `src/main.cpp:1290-1293`,
  `:1360-1362`, `:1415-1417`, `:1463-1465`.
- Used by the render-pass path: `src/main.cpp:9426-9430`.

There is no actor handle, form ID, node name, topology hash, or generation
attached to this pointer. Identity is raw pointer equality. A destroyed shape
whose address is reused before the next 16 ms probe would be treated as the
same target. `RebindDrivenEyeNodeOnly(nullptr)` clears the node state but not
this pointer (`src/main.cpp:805-838`, `:12550-12551`).

### 4.2 A single active profile, not a per-actor binding

`Config` stores one `activeProfileIndex` and one
`activeProfileGeneration` (`src/Config.h:45-51`). `IsActorEnabled` mutates
them as a side effect (`src/Config.cpp:427-495`):

```cpp
activeProfileIndex = a_index;
++activeProfileGeneration;
```

The loop returns the first profile that matches the queried actor. There is no
map from actor identity to profile. `IsEnabled()` is effectively unused; the
current caller uses `IsActorEnabled(player)` only (`src/main.cpp:12537`).

This is sufficient for a player-only plugin, but not for FERF's multi-actor
retargeting. Two actors that match different profiles would repeatedly
overwrite the global index and bump the generation, invalidating the TRI cache
on every switch (`src/main.cpp:1802-1813`). The same generation is also used
to decide when to reload `FRTRI003` data, so profile thrash becomes asset
thrash.

### 4.3 Multi-actor isolation is absent

The singleton state is broader than the shape pointer:

- one material pointer: `g_drivenEyeMaterialPtr` (`src/main.cpp:388`),
- one driver coordinate and count: `src/main.cpp:385-386`,
- one `DrivenNodeState`: `src/main.cpp:730-796`,
- one AE stable-coordinate cache: `src/main.cpp:393-396`,
- one AE feedback material: `src/main.cpp:431`.

Only the player is probed (`src/main.cpp:12450`, `:12537`). The AE material
hook explicitly ignores other actors' materials, because the native loop can
visit them (`src/main.cpp:7475-7481`), but that is a filter, not isolation.
The native `ApplyMorphs` wrapper also filters by the single shape pointer
(`src/main.cpp:1415-1417`). Consequently, only one actor's eye can be driven
at a time, and no NPC-specific state exists.

The code's own comment at `src/main.cpp:7475-7481` is useful evidence that the
engine's eye loop is multi-actor: TRIEMF deliberately compares the material to
one global pointer before capturing the coordinate.

### 4.4 In-place native argument edits and dispatcher capacity

`OverrideNativeEyeMorphArguments` mutates the engine's arrays in place
(`src/main.cpp:1346-1406`):

- It clamps the scan to 54 entries: `const auto boundedCount =
  std::min<std::uint32_t>(a_count, 54)` (`src/main.cpp:1380`).
- It overwrites any existing slot 50..53 with the mapped weight
  (`src/main.cpp:1381-1389`).
- When `a_allowAppend` is true, it appends missing eye slots only while
  `a_count < 54` (`src/main.cpp:1391-1405`).
- The single dispatcher passes `a_allowAppend=false`
  (`src/main.cpp:1457`), matching the comment that the single dispatcher has
  one-entry stack buffers (`src/main.cpp:1395-1397`).

The all-morph dispatcher is therefore assumed to have a writable 54-entry
stack array. That capacity is not proven by a type or a size check in this
tree; it is a source comment and a defensive clamp. The single path cannot
overflow because append is disabled. The wrappers pass the possibly increased
`a_count` to `ApplyMorphs` (`src/main.cpp:1417-1421`), but the caller's own
copy of the count is not updated. Whether the caller reuses its count or the
arrays after the call is `UNKNOWN`.

The edit is absolute, not additive: each matching slot is replaced with the
mapped weight. If another mod also owns slots 50..53, TRIEMF wins at this call
boundary unless a later hook rewrites the arrays again. There is no
arbitration or restore.

### 4.5 Driver cache and generation

The driver cache is a packed 64-bit pair plus a counter
(`src/main.cpp:385-386`). `CacheFaceEyeMorphDriver` applies a dead zone and
stores the pair (`src/main.cpp:1125-1136`). `ReadNativeEyeMorphDriverCoordPacked`
prefers the latest AE material-hook coordinate when the material matches and
the hook count is fresh; otherwise it falls back to the probe cache
(`src/main.cpp:1138-1191`).

Generation-like state is fragmented:

- `Config::activeProfileGeneration` invalidates the loaded TRI set
  (`src/main.cpp:1802-1813`).
- `g_drivenEyeState.materialHookCountAtInit` is a global hook counter used for
  freshness (`src/main.cpp:10263-10265`, `:10373`).
- `g_aeStableNativeEyeCoordTimestampUs` holds an AE coordinate for up to
  700 ms (`src/main.cpp:1169-1184`, `:336`).
- There is no target-generation, actor-generation, or material-generation
  counter. Raw pointers are the identity.

`RebindDrivenEyeNodeOnly` deliberately preserves the latch/smoothing state
across POV rebinds (`src/main.cpp:798-838`), but it resets some AE caches
(`:830-834`). This is a targeted heuristic, not a general cache-generation
design.

### 4.6 `StageNativeEyeFaceGenMorphs` does not stage

The function name and the documentation imply that weights are staged for the
native dispatcher. The code does the opposite:

- It checks target/flags/install state (`src/main.cpp:1277-1293`).
- It logs `a_weights` once (`src/main.cpp:1295-1304`).
- It returns true without storing `a_weights` (`src/main.cpp:1305`).

The hook then recomputes the weights from
`ReadNativeEyeMorphDriverCoordPacked()` at dispatch time
(`src/main.cpp:1365-1378`). On AE this can be a newer material-hook coordinate
than the probe value logged by `StageNativeEyeFaceGenMorphs`. The logged
“stagedWeights” are therefore diagnostic, not necessarily the applied values.

The only caller is the legacy dynamic-vertex branch
(`src/main.cpp:10501-10507`), and the returned boolean only gates
`kDriveEyeDynamicVertices` work. Since that flag is false
(`src/main.cpp:320`), the function's practical effect is a one-time log and a
target check.

Classification: **REWRITE**. FERF should not use a function named “stage” that
does not own the staged state.

### 4.7 Legacy FaceExpression path is unreachable

There are three independent pieces of evidence:

1. `kDriveFaceExpressionProbe` is `false` (`src/main.cpp:317`), so
   `DriveFaceExpressionProbe` returns immediately (`src/main.cpp:12313-12317`).
2. `WriteEyeCoordMorphsImmediate` has no callers; only its definition exists
   (`src/main.cpp:1211-1235`).
3. `UpdateDrivenEyeNode` has an unconditional `return` at
   `src/main.cpp:12062`, before the entire legacy expression/vertex block at
   `src/main.cpp:12064-12272`. The later `useLegacyFaceEyeSlots` branch
   (`src/main.cpp:12169-12186`) is therefore dead code.

This means the old “write speech/final expression slots and optionally write
dynamic vertices” path is not part of the current production behavior. The
current production behavior is the native `ApplyMorphs` argument rewrite.

### 4.8 `ClearFaceEyeMorphs` side effects

`ClearFaceEyeMorphs` is live (`src/main.cpp:9057-9087`). It:

- resets the global smoothing/latch/last-look state (`:9063-9074`),
- writes zero to `speechExpression[50..53]` and `finalExpression[50..53]`
  (`:9076-9083`),
- sets `dirty = true` and `forceUpdate = true` (`:9085-9086`).

Call sites:

- MCM disable cleanup (`src/main.cpp:10180-10185`), gated once by
  `g_mcmDisableCleanupPending`.
- Eye-track-handle change (`src/main.cpp:10257-10272`).
- Config-blocked actor (`src/main.cpp:12537-12552`).
- A dead call after the unconditional return
  (`src/main.cpp:12076-12083`), which is not reachable in the current tree.

The config-blocked call is the most dangerous. `LogPlayerProbe` runs every
16 ms; when the actor does not match, it calls `ClearFaceEyeMorphs` every
time, then returns. That repeatedly writes the four slots and sets
`dirty/forceUpdate` continuously. It also does not clear
`g_drivenEyeShapePtr`, `g_drivenEyeMaterialPtr`,
`g_faceEyeMorphDriverCoordPacked`, or `g_faceEyeMorphDriverCoordCount`.
Therefore the native dispatcher/render hooks can remain armed against the old
target while the cleanup continually stomps the expression slots.

This is a fail-open configuration path: the actor is “skipped” for target
updates, but not disarmed for the already-installed hooks. It is a strong
argument for FERF to have an explicit per-target armed/disarmed state, not
just a config predicate.

### 4.9 Packed UV consistency

The packed coordinate is a pair of raw IEEE-754 float bit patterns:

- `PackEyeCoord`: `uint32(u) | (uint64(uint32(v)) << 32)`
  (`src/main.cpp:1020-1025`).
- `UnpackEyeCoord`: inverse (`src/main.cpp:1027-1035`).

OG captures the full 8-byte `rax` that is stored to the material's
`texCoordOffset[0]` (`src/main.cpp:7332-7355`). AE captures U and V separately
from the two SSE stores (`src/main.cpp:7482-7489`). Both paths therefore
produce the same logical U/V pair.

The AE path uses a double read to reject a capture between the two 4-byte
stores (`src/main.cpp:1154-1159`), but the globals are plain
`std::uint64_t`, not atomics (`src/main.cpp:382-387`). On x64 an aligned
8-byte load/store is atomic in practice, but the C++ data race is still
undefined behavior. The render hook and the game task thread are different
threads. FERF should use `std::atomic<uint64_t>` or a lock-free typed
snapshot.

The driver mapping is:

- `+U -> lookLeft`, `-U -> lookRight`
- `+V -> lookUp`, `-V -> lookDown`
- dead zone `0.012`, scale 20.0, clamp `[0,1]`

See `src/main.cpp:1060-1080` and `:379-381`. The direction convention is not
verified in this audit; it is a static reading of the code. It must be
validated against the actual TRI morph axes in-game.

The parser never compares the TRI UV block with the live NIF/shape. It only
uses UV bytes to advance the file offset (`src/main.cpp:1651-1657`). “Packed UV
consistency” is therefore only ensured at the material-coordinate level, not
at the mesh/TRI topology level.

### 4.10 TRI parsing and topology identity

`ParseFrTri003EyeMorphs` reads the header, vertex/triangle counts, and morph
count (`src/main.cpp:1635-1649`), skips base vertices, indices, UVs, and a
second index block (`src/main.cpp:1651-1657`), then parses name/scale/int16
delta records (`src/main.cpp:1662-1698`). It accepts `LookR`/`LookL` aliases
and ignores all other morph names (`src/main.cpp:1609-1633`). It requires all
four names and matching vertex counts (`src/main.cpp:1700-1710`).

Important limits:

- Vertex order is not checked.
- UVs are not checked.
- Triangle indices are not checked against the live shape.
- The four names are not checked against the engine's FMD records.
- `morphCount` is capped at 512; duplicate names simply overwrite earlier
  entries in `AssignTriMorphByName`.

`FindDrivenEyeTarget` scores shapes by vertex-count match (+100), FOD (+30),
FMD (+30), dynamic RTTI (+10), and eye material feature (+40)
(`src/main.cpp:8047-8094`). A threshold of 60 is enough to accept a candidate
(`src/main.cpp:8134-8145`). Consequently:

- FOD + FMD without an eye material already scores 60.
- A vertex-count match plus FOD is 130, regardless of material.
- If `g_eyeTriMorphs` failed to load, a FOD+FMD shape can still be selected
  because the “loaded TRI” rejection only applies when `hasLoadedTri` is true
  (`src/main.cpp:8060-8069`).

This contradicts the README's failure-mode wording that a missing TRI should
produce “no driven-eye node found” (`docs/独立种族接入指南.md:184-185`). The
code can bind a target without a parsed TRI; `StageNativeEyeFaceGenMorphs`
does not require `g_eyeTriMorphs` either. This is a fail-open target-selection
path.

`Config::eyeHeadPartFormIDs` is used to discover TRI paths
(`src/main.cpp:1825-1857`), but it is not used to constrain the final shape
selection. A configured TRI from another eye HeadPart can therefore supply the
vertex-count signature for a shape that is not the player's actual eye
HeadPart.

### 4.11 The parsed TRI is not the applied deformation

The native dispatcher hook writes only morph indices and weights
(`src/main.cpp:1367-1378`). It does not read `g_eyeTriMorphs` deltas. The
native `ApplyMorphs` target uses the engine's FMD/morph data. The parsed
`FRTRI003` deltas are used only for:

- target vertex-count matching (`src/main.cpp:8060-8061`),
- source-path logging (`src/main.cpp:8138-8143`),
- the disabled dynamic-vertex fallback (`src/main.cpp:10523-10566`).

Therefore the documentation statement that the four TRI data groups are
loaded from the HeadPart and applied (`docs/原生FaceGen眼部TRI桥接.md:24-28`)
is only half true: the HeadPart TRI is read for discovery, but the actual
deformation comes from the engine's already-loaded FMD data. If the engine
loaded a different TRI than the parser (override order, BA2 vs loose, a
different HeadPart), the target can still match by vertex count while the
native morph data differs.

This is a key FERF design lesson: validate the live FMD record names and the
live topology, not just a separately parsed TRI file.

### 4.12 Render/material hooks

The active render-side seams are:

- OG eye material UV0 write at RVA `0x9C08AC`, 14 bytes stolen, with an exact
  byte check (`src/main.cpp:7299-7310`).
- AE EyeTrackingService UV writes at `0x97E428` and `0x97E4A7`, 0x18 bytes
  each, exact byte checks (`src/main.cpp:7399-7431`).
- AE EyeTrackingService entry at `0x97DE83`, 8 bytes
  (`src/main.cpp:7798-7811`).
- AE EyeTrackingService return at `0x97E6D3`, 15 bytes
  (`src/main.cpp:7916-7932`).
- OG/AE `BSLightingShader` material UV upload at `0x289DB28` / `0x223357C`,
  6 bytes, exact byte check (`src/main.cpp:7619-7636`).
- `BSLightingShaderProperty::GetRenderPasses` via vtable slot `0x2B`
  (`src/main.cpp:7977-8003`), no byte/target validation.

The material-upload hook writes a neutral U/V pair and jumps to
`target + 0x13` for the “neutral” path (`src/main.cpp:7696-7705`). The
original return `target + stolenSize` is byte-checked indirectly by the
pattern at `target`, but `target + 0x13` is a hard-coded mid-function jump
that is not validated. If another patch changes instruction spacing, this can
land in the middle of an instruction.

`GetRenderPasses_Hook` temporarily replaces the material's `texCoordOffset[0]`
and `[1]` with neutral values, calls the original, then restores them
(`src/main.cpp:9463-9496`). This assumes the original consumes the material
synchronously. If it defers or caches the pointer/values, the restore races
the renderer. This is an inference; no runtime proof is present here.

The vtable hook overwrites slot `0x2B` before checking whether the original
pointer is null (`src/main.cpp:7988-7993`). If `write_vfunc` returns null,
the hook is already installed and will return null for all calls. This is a
partial-install hazard.

### 4.13 Hook transactionality and partial install

The native dispatcher installer is the clearest example
(`src/main.cpp:3719-3803`):

1. `g_nativeEyeDispatchHookAttempted.exchange(true)` happens before all
   checks (`:3721-3723`). A failed verification permanently prevents a retry.
2. All/single CALL targets are verified before any write
   (`:3768-3771`), which is good.
3. The AE update call is verified before any write (`:3775-3783`), also good.
4. Writes happen in order: update, all, single (`:3787-3791`).
5. `g_nativeEyeDispatchInstalled` is set only after all writes
   (`:3792`).

There is no `try`/`catch` and no rollback. If the first `write_call` succeeds
and the second throws or fails, the first hook remains installed. Worse, the
wrapper `OverrideNativeEyeMorphArguments` does not check
`g_nativeEyeDispatchInstalled` (`src/main.cpp:1353-1362`); only
`StageNativeEyeFaceGenMorphs` does (`:1283`). A partial install can therefore
still mutate engine arrays while the “installed” flag is false.

The material hooks have the same pattern: `g_eyeMaterialWriteHookAttempted`
is set before checks (`:7285-7287`), AE branch0/branch1 are verified before
writes (`:7418-7431`), then installed separately (`:7591-7594`). A failure
between branch0 and branch1 leaves branch0 active and no retry.

For FERF, a transactional installer should either verify every seam and
prepare every trampoline before the first write, or record per-seam success
and roll back on failure. “Attempted” should not be set until the seam is
known to be installable.

### 4.14 Original CALL target validation

`verifyCall` is a genuine relative-CALL check
(`src/main.cpp:3743-3766`):

- first byte must be `0xE8`,
- read the rel32 at `call + 1`,
- compute `call + 5 + rel32`,
- require equality with the runtime-resolved `ApplyMorphs` address.

The expected address comes from `kNativeEyeMorphApplyAddress`
(`src/main.cpp:298-314`), a `REL::VariantID` with OG and AE offsets. The
runtime is gated by `IsSupportedRuntime()` (`:3728-3731`), so an AE 1.11.240
process never reaches the writes. This is good fail-closed behavior for the
call sites, but it does not validate the *contents* of `ApplyMorphs` or the
surrounding dispatcher logic. It only proves that the call still points at
the expected entry RVA for this exact runtime.

The AE update call is also checked (`:3775-3782`). The render/material hooks
use exact byte patterns instead of CALL validation. `GetRenderPasses` uses
neither.

### 4.15 Documentation claims vs code evidence

| Claim | Documentation evidence | Code evidence | Assessment |
| --- | --- | --- | --- |
| The HeadPart TRI is parsed and its four morph groups drive the eye | `docs/原生FaceGen眼部TRI桥接.md:24-28`, `docs/独立种族接入指南.md:35-60` | Parsed data is used for vertex-count discovery (`src/main.cpp:8060-8061`); the native hook writes only indices/weights (`:1367-1378`); native FMD supplies the deformation | **partly misleading**: the TRI is discovery input, not the applied delta |
| `StageNativeEyeFaceGenMorphs` stages the four current weights | `docs/原生FaceGen眼部TRI桥接.md:47-48` | The function only logs `a_weights` and returns true (`src/main.cpp:1277-1306`); the hook recomputes from the global cache (`:1365-1378`) | **doc overstates**; function does not own staged state |
| The old post-expression mirror and shared expression writes are closed | `docs/原生FaceGen眼部TRI桥接.md:45-46`, `docs/版本兼容审计.md:17-19` | Continuous legacy path is dead (`src/main.cpp:12062`, `:12064-12272`), but `ClearFaceEyeMorphs` still writes `speechExpression[50..53]` and `finalExpression[50..53]` (`:9076-9086`) | **partly true**; cleanup still mutates native expression slots |
| A config-blocked actor is skipped safely | `docs/独立种族接入指南.md:186` | The blocked path clears state but does not clear the target/material pointers or driver count (`src/main.cpp:12537-12552`); hooks remain armed | **false as a fail-closed claim** |
| A missing TRI yields “no driven-eye node found” | `docs/独立种族接入指南.md:184-185` | FOD+FMD alone scores 60 and passes the threshold (`src/main.cpp:8047-8094`, `:8134-8145`); no TRI is required | **false in code**; a FOD/FMD shape can bind without TRI |
| OG/AE unified path compiles and links | `docs/版本兼容审计.md:56` | Current worktree deleted the compat headers, changed `pch.h`/`xmake.lua`, and replaced the DLL (`git status`); no build log/hash | **UNKNOWN for the current tree** |
| HME is a read-only extension-table/FaceGen observation POC | `docs/头部额外形态原生POC评估.md:141-143` | HME writes dynamic vertices and, on OG, injects native morph sliders (`HME src/main.cpp:206-314`, `:328-397`) | **stale/partial**; HME is not read-only |
| The head-extension POC has not written runtime code | `docs/头部形态键176边界取证.md:236` | `docs/头部额外形态原生POC评估.md:141-144` says the POC exists and is built; HME contains a write path | **doc-vs-doc inconsistency**; the 176 document is older |

## 5. Hook compatibility inventory

All addresses are runtime-specific. “Validated” means the code checks bytes
and/or the CALL target before writing; it does not mean runtime-tested.

| Seam | Runtime | Address / basis | Hook form | Validation | Transactionality | FERF use |
| --- | --- | --- | --- | --- | --- | --- |
| FaceGen `ApplyMorphs` all dispatcher call | OG 1.10.163 | `0x685E0E` -> `0x683C90` | `write_call<5>` | E8 + rel32 target (`src/main.cpp:3743-3766`) | two call sites verified before writes; no rollback | re-derive for 1.10.163; mechanism reusable |
| FaceGen `ApplyMorphs` single dispatcher call | OG 1.10.163 | `0x685EA2` -> `0x683C90` | `write_call<5>` | same | same | same |
| FaceGen `ApplyMorphs` all dispatcher call | AE 1.11.221 | `0x6E89CB` -> `0x6E6670` | `write_call<5>` | same | same | **do not reuse RVA**; re-derive 1.11.240 |
| FaceGen `ApplyMorphs` single dispatcher call | AE 1.11.221 | `0x6E8A52` -> `0x6E6670` | `write_call<5>` | same | same | **do not reuse RVA** |
| AE FaceGen update call | AE 1.11.221 | `0x6E7FE1` -> `0x6E8BF0` | `write_call<5>` | E8 + rel32 | diagnostic only | optional diagnostic |
| OG eye material UV0 write | OG 1.10.163 | `0x9C08AC`, 14 bytes | `write_jmp<5>` + NOP | exact 14-byte pattern | no rollback | eye-specific; reference only |
| AE EyeTrackingService UV write 0 | AE 1.11.221 | `0x97E428`, 0x18 bytes | `write_jmp<5>` + NOP | exact 0x18-byte pattern | branch0/branch1 verified before writes; no rollback | eye-specific |
| AE EyeTrackingService UV write 1 | AE 1.11.221 | `0x97E4A7`, 0x18 bytes | same | same | same | eye-specific |
| AE EyeTrackingService entry | AE 1.11.221 | `0x97DE83`, 8 bytes | `write_jmp<5>` + NOP | exact bytes | no rollback | eye-specific |
| AE EyeTrackingService return | AE 1.11.221 | `0x97E6D3`, 15 bytes | `write_jmp<5>` + NOP | exact epilogue bytes | no rollback | eye-specific |
| OG `BSLightingShader` UV upload | OG 1.10.163 | `0x289DB28`, 6 bytes | `write_jmp<5>` + NOP | exact 6-byte pattern | no rollback; `+0x13` unvalidated | eye-specific |
| AE `BSLightingShader` UV upload | AE 1.11.221 | `0x223357C`, 6 bytes | same | same | same | eye-specific |
| `GetRenderPasses` | OG/AE | vtable `BSLightingShaderProperty[0]`, slot `0x2B` | `write_vfunc` | none | overwrites before null check | **REWRITE**; add validation and rollback |

Unused diagnostic hooks in the source (OG eye-coordinate chain, `0x9C...`,
`0xD3...`, blend/target/pre-target, etc.) are not installed by
`InitPlugin` (`src/main.cpp:12730-12765`). They are reference material, not
active behavior.

## 6. Classification for FERF

Classification is technical, not a license grant. TRIEMF has no license file;
see section 7.

| Mechanism | Class | Rationale |
| --- | --- | --- |
| Native FaceGen `ApplyMorphs` call-site replacement | **REUSE** (mechanism) | Correct layer for “engine owns timing”; requires re-derived addresses and transactional installation. |
| `verifyCall` E8/rel32 target check | **REUSE** | Simple and strong for CALL seams; extend with function-entry byte checks. |
| In-place index/weight override | **ADAPT** | Needs per-actor/per-target arrays, capacity proof, and a restore/ownership policy. |
| 54-entry all / one-entry single capacity assumption | **REFERENCE_ONLY** | Useful hypothesis; must be proven by disassembly/ABI work before use. |
| Single global target/material/state | **EXCLUDE** | Directly blocks multi-actor support and has stale-pointer risk. |
| `Config` profile matching | **ADAPT** | Filter logic is useful; `activeProfileIndex` must become per-actor. |
| `FRTRI003` parser | **ADAPT** | Good format evidence; add topology/UV/order validation and sparse storage. |
| `StageNativeEyeFaceGenMorphs` | **REWRITE** | Does not stage; replace with an explicit per-target weight snapshot. |
| `ClearFaceEyeMorphs` | **EXCLUDE** for FERF-01 | Writes native expression arrays; FERF-01 must not modify those arrays. |
| Legacy FaceExpression/dynamic-vertex block | **EXCLUDE** | Unreachable dead code; not production evidence. |
| Eye-material UV neutralization | **REFERENCE_ONLY** | Eye-specific and invasive; FERF retargeting should not inherit it without a separate decision. |
| AE feedback entry/return hooks | **REFERENCE_ONLY** | Eye-specific; useful evidence about the engine's feedback loop. |
| Packed 64-bit coordinate cache | **REWRITE** | Plain globals and no per-actor generation; use atomics/typed snapshots. |
| TRI profile-generation invalidation | **ADAPT** | The generation idea is useful; combine with actor/target generation. |
| Runtime profile enum and fail-closed check | **ADAPT** | Extend to 1.11.240; keep explicit per-runtime data. |
| 176-boundary research | **REFERENCE_ONLY** | Valuable static evidence for FERF's 176+ experiments; not runtime proof. |
| Workspace-specific config/build layout | **EXCLUDE** | TRIEMF layout is not a FERF architecture. |

## 7. License and redistribution

No `LICENSE`, `COPYING`, or license text exists in the audited tree.
`mod.json` (HEAD) marks the source as `workspace-owned` with no repository
(`mod.json:10-15`). The README's own research-integrity text says reference
projects are not redistributed (`README.md`), but there is no grant for
TRIEMF itself.

Default copyright applies. Do not copy TRIEMF source, comments, or
documentation into FERF. Re-derive the technical facts independently and cite
this audit as evidence. RVA values, byte patterns, and observed engine
behavior are factual findings; the source expression is not licensed for
reuse.

## 8. Explicit UNKNOWNs

- Whether the native all-morph dispatcher really has a writable 54-entry
  stack array; the source comment is the only evidence here.
- Whether the engine reuses the mutated index/weight arrays after
  `ApplyMorphs` returns.
- Whether the OG material hook's 8-byte `rax` always contains a valid U/V
  pair; the code assumes it.
- Whether the four TRI names map to native FaceGen slots 50..53 by name at
  engine load; the plugin never checks the FMD records.
- Whether TRI vertex order, UVs, and triangle indices match the live NIF; the
  parser only checks counts.
- Whether `eyeHeadPartFormIDs` actually restricts the selected shape; in code
  it only supplies TRI paths.
- Whether `ClearFaceEyeMorphs` conflicts with FEE or other mods that own
  expression slots 50..53; TRIEMF only logs FEE state
  (`src/main.cpp:12623-12655`).
- Whether a destroyed shape/material pointer can be reused before the next
  probe; there is no generation/handle validation.
- Whether the current worktree (after deleting the compat headers and
  changing `pch.h`/`xmake.lua`) builds; no build was run.
- Whether the current `data/F4SE/Plugins/TRIEyeMovementFramework.dll`
  (1,782,784 bytes, SHA-256
  `24b4bab6e0f4bff2130ae8861619d3781010fab38f7d6e1675eaf2f11d0ca35e`)
  corresponds to the current source. The docs claim a successful build
  (`docs/版本兼容审计.md:56`), but no build log or source hash is present.
- Whether AE 1.11.221 and OG 1.10.163 were runtime-validated in the exact
  configuration documented; no runtime logs are part of this input.
- Whether `target + 0x13` is a valid neutral-path return for all supported
  builds of each runtime; it is hard-coded and not byte-validated.
- Whether the `GetRenderPasses` vtable slot and material temporaries are safe
  against deferred rendering; no runtime proof is present.
- Whether another plugin hooks the same FaceGen/material seams; load-order
  conflict behavior is not modeled.

## 9. FERF recommendations

1. Treat TRIEMF as evidence for the *seam* (native `ApplyMorphs` call sites),
   not as a reusable implementation.
2. Build a per-actor/per-target state object keyed by a stable actor handle,
   shape identity, and generation. Never use one global shape/material
   pointer.
3. Make the native argument rewrite a pure function of an explicit
   `TargetMorphState`; do not recompute from global caches inside the hook.
4. Replace “attempted” one-shot installation with a transactional installer:
   verify all seams, prepare all trampolines, install, and roll back on any
   failure.
5. Validate the live FMD record names and live topology (vertex count, UV
   hash/order, triangle signature) before driving a target.
6. Keep FERF-01 read-only toward native expression arrays. Do not port
   `ClearFaceEyeMorphs`.
7. Re-derive all AE 1.11.240 addresses from the 1.11.240 binary. Do not add
   1.11.240 to TRIEMF's 1.11.221 table and do not reuse its RVAs.
8. Instrument fail-closed counters: target bound, target stale, hook armed,
   hook installed, dispatch seen, apply seen, and per-actor generation.
