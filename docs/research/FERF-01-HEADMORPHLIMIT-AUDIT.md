# FERF-01: HeadMorphLimit 0.3.0 Audit

## Scope

This audit covers the local reference package at
`research-local/references/HeadMorphLimit_0.3.0`. It does not modify the
reference material, does not load a game, and does not claim real-game
validation.

Status labels used below:

- `VERIFIED_STATIC`: file identity or relevant source/disassembly was inspected
  locally.
- `VERIFIED_OFFLINE`: an isolated offline fixture was executed successfully.
- `HISTORICAL`: a supplied report or result whose original inputs were not
  independently replayed.
- `INFERRED`: supported by static reasoning but not observed end-to-end.
- `UNKNOWN`: required artifact or runtime evidence is absent.

## 1. Package and hash inventory

The reference directory contains 29 files. No standalone distribution manifest
is present. `engine_validation/release.json` is the only release metadata file.
The complete generated inventory is
`research-local/manifests/headmorphlimit-inventory.json`.

The critical header identity is exact:

| Item | Recorded | Actual | Result |
|---|---:|---:|---|
| `source/src/OGNamedLimit.h` size | 3,297 | 3,297 | `VERIFIED_STATIC` |
| `source/src/OGNamedLimit.h` SHA-256 | `6264d6174b8b9336d152be2871da21c397e44801a2dbe09610f1e34424e93b82` | same | `VERIFIED_STATIC` |

Other inspected identities:

| File | Bytes | SHA-256 |
|---|---:|---|
| `source/src/main.cpp` | 1,455 | `d225244a965630dae8863d74a2ac997a0bc826ffd4e2ad92aa157b3349ec1752` |
| `source/src/OGNamedLimit.cpp` | 5,244 | `e1a104c6e45957005730922e567cf3ea5fb07d184eb12087ac6c68b2999bf63a` |
| `source/tests/overflow_cases.cpp` | 3,692 | `8268f4bc4289ccd953d3a7a5aa298756b1fdd94d9aad4902c5c2c2ee95f6d701` |
| `engine_validation/test_bridge.cpp` | 1,375 | `af82d591390e86cf8bf42edafdc28ed8a77e2eea02bcef3859a2041da8033873` |
| `engine_validation/verify_og.py` | 17,559 | `5cef58373b79f8b485939f361b5a38c8093aa01802e3c7b1005b493e61930001` |
| `engine_validation/results.json` | 19,680 | `d6147acd73ddf218baf8248e5399b2e4d7555f9a8c73e434e065b2db5c6910f9` |
| `engine_validation/release.json` | 459 | `a68ef60436410bceef21b4d3241e876012a609f0df679aae60532aa832b391c1` |
| `source/tests/check_plugin.py` | 2,272 | `dc6e7d696ba63554c22bd07321ad3a091db14a8cd27a05e9ba792c338c269603` |

The three supplied HME020 selector ZIP hashes match the values in
`asset_tools/independent_verification.json`:

| ZIP | SHA-256 |
|---|---|
| `Select_mouth_I_4_HME020_OG_MO2.zip` | `8fa0fa4a64d06ca3423a40058264eccef37258a5ff67e9f2f76d2d5fc319bf6c` |
| `Select_mouth_tehepero_2_HME020_OG_MO2.zip` | `6209f7bdcae54d050da010fdc463ceadb2947afba87d339443cd6be7d5db9c9d` |
| `Select_Option_tear_simple_R_HME020_OG_MO2.zip` | `bc3dc1fdcd7db5a026726f0c3520af7f067937cd99be4e6f8dea94946f0d399a` |

These are selector packages for the older HME 0.2.0 DLL, not the declared
HeadMorphLimit 0.3.0 release.

`release.json` declares a 404,480-byte DLL with SHA-256
`976cb1315620d493e806f95cc4b8e238078afb7b50cc2179de4c7837fe9ce12c`
and a runtime ZIP with SHA-256
`66696d5c5d3dd503aa1daac1551a9702f1811782f8f790129faab1ec8ae63e30`.
Neither artifact is present. Consequently `check_plugin.py` cannot be run
against the claimed 0.3.0 release. Release-artifact status: `UNKNOWN`.

The PDF and name/index tables are `HISTORICAL`: they are evidence supplied by
the package, but their original game assets are absent. The PDF itself states
that the package does not include the VRoid head TRI used for its examples.

## 2. Native named-lookup design audit

The core fallback is `HME::OG::FindNamedOverflow` in
`source/src/OGNamedLimit.h:56-89`. The hook wrapper is
`LookupWithOverflow` in `source/src/OGNamedLimit.cpp:21-50`.

| Property | What the code does | Evidence | Status |
|---|---|---|---|
| Native priority | Calls the original lookup first and returns any native match immediately. Fallback runs only after a native null. | `OGNamedLimit.cpp:24-28` | `VERIFIED_STATIC` |
| High-record search | Searches the same `HeadMorphData` table from index 176 through `count - 1`. Returns the first matching DIFF record with a nonzero packed count. | `OGNamedLimit.h:65-88`; actual clamp cap at `0x683484-0x68357D` | `VERIFIED_STATIC` |
| Fixed animation names | Before returning a high record, scans 54 animation-channel name handles and returns null on a match. This deliberately keeps the 54 fixed animation names out of the chargen fallback. | `OGNamedLimit.cpp:36-37`; `OGNamedLimit.h:74-78`; extracted channel table | `VERIFIED_STATIC` / `VERIFIED_OFFLINE` for the logic |
| Duplicate low-index records | If any record in indices 0..175 has the same interned name handle, the fallback returns null, regardless of that low record's type or packed count. This is conservative and prevents changing a name the native loader deliberately omitted. | `OGNamedLimit.h:79-85` | `VERIFIED_OFFLINE` in the 26-case contract fixture |
| DIFF versus STAT | Only `candidate.type == 0` is accepted. Type 1 (STAT) is excluded. | `OGNamedLimit.h:71`; C++ fixture | `VERIFIED_OFFLINE` |
| Empty/capacity checks | Rejects null head, null table, null name, null difference buffer, `count <= 176`, and `count > capacity`. | `OGNamedLimit.h:61-66` | `VERIFIED_OFFLINE` |
| Resource-local identity | There is no global record cache. The search is over the table addressed by the `head` argument. Two tables using the same shared interned-name token return their own respective records. | `OGNamedLimit.h:64-86`; 26-case fixture | `VERIFIED_OFFLINE` |
| Record lifetime | The returned pointer is into the caller's existing chargen resource table. The wrapper does not acquire a reference or retain geometry/actor/resource pointers. The source comment requires the native resource reference to remain alive until apply. | `OGNamedLimit.h:54-55`; `OGNamedLimit.cpp:38-49` | `INFERRED` |
| Hook installation fallback | Exact file version is checked first. The call context, lookup entry, difference accessor, and animation-table reference are byte-checked. If any check fails, or branch-pool allocation/space fails, the hook is not written and the function returns false. The plugin load handler returns that result. | `OGNamedLimit.cpp:53-100`; `main.cpp` | `VERIFIED_STATIC`; runtime failure behavior `UNKNOWN` |
| Evaluator handoff | The named apply path receives the returned record, checks type/weight and model-vertex capacity, then applies packed groups and tail vertices through the FOD model-space branch. | `0x683BE0-0x683C84`, `0x682580-0x68269F`, `0x682A90-0x682F44` | `VERIFIED_OFFLINE` for the exercised path |

The actual hook's argument setup is consistent with the implementation:

- `0x683C1B` is the five-byte call to the original lookup at `0x684010`.
- The call's result is stored and tested at `0x683C20`.
- The call-site context bytes and the original lookup prologue match both
  available OG images.
- The animation-table `lea` at `0x6834E7` resolves to `0x5A00F00`.

The evaluator is more restrictive than the fallback helper:

- It accepts DIFF (`type == 0`) only with weight in the static `[-1.0, 1.0]`
  range. The verifier does not exercise negative weights.
- It requires the output/FOD model vertex count to be at least the record's
  `modelVertexCount` (`cmp r9d, [rcx+0x30]`, `0x682AB2`).
- It consumes the record's packed count, run bytes, and model-space branch.
- The named apply function returns success based on lookup success, not proof
  that the subsequent geometry apply produced a visible change.

`FindNamedOverflow` itself does not validate `modelVertexCount`, run count, or
`packedVertexCount <= modelVertexCount`. That is acceptable only under the
trusted loader-produced record contract; malformed assets are outside what this
helper proves. The actual evaluator's model-count check covers the normal skip
case but is not a full validator.

### What this proves

- A native low-index result always wins.
- A high DIFF record can be returned from the same loaded resource after native
  lookup misses.
- Zero-packed and STAT records are rejected.
- A fixed animation-channel name is not admitted by the chargen fallback.
- Same-name records in different resources do not cross-resolve.
- The returned object is the exact record in that resource, not a copy.

### What this does not prove

- It does not prove that a running F4SE DLL hooks the old call site correctly.
- It does not prove resource loading, interned `BSFixedString` lifetime,
  actor/FOD lifetime, rendering, saves, or cache behavior in a live game.
- It does not prove every vanilla caller of the named lookup.
- It does not extend the 54-channel expression/lip animation dispatcher.
- It is not a realtime expression driver. The supported path is the CharGen DIFF
  named lookup; expression animation is a separate channel system.
- It does not establish that a high record will visibly affect geometry when
  the caller chooses a non-FOD branch.

## 3. `engine_validation/verify_og.py` fixture

### Locked image gate

The verifier hard-codes:

`9a147a35686691ac6c52c2b3bc24027fc26119c2eb77716e10900af29a61609e`

Neither available image matches that whole-file hash:

| Image | Bytes | SHA-256 | Matches locked gate |
|---|---:|---|---|
| `E:\Workspaces\FO4\projects\DualWieldFramework\build\ghidra\input\Fallout4-1.10.163.exe` | 65,503,104 | `de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1` | No |
| `E:\Workspaces\FO4\vendor\ghidra\inputs\f4\og\Fallout4.exe.unpacked.exe` | 65,503,232 | `c53500f71ae7e9151183a67010d7959831fa48d75327b8c7a2e825ce4ec382dd` | No |

Both are `1.10.163.0`. The two images differ as whole files, but every
range used by the verifier is byte-identical between them:

| Slice | Range | Bytes | SHA-256 |
|---|---|---:|---|
| clamp/register | `0x683484..0x68357E` | 250 | `448f453aa967c418b186969af661c0b401b85541ddcf8ec9ff857c30e1f0dea6` |
| native lookup | `0x684010..0x6840C9` | 185 | `d4278db1902427166008f516607cf5c97c63cf6a31809b593135e537623c87c9` |
| primary apply | `0x682A90..0x682F45` | 1,205 | `ea792f59bc748c4b7b2de95637d4dcfbf0c61fe6fe1e5a2c7822cac811691e24` |
| named apply | `0x683BE0..0x683C85` | 165 | `e482df68d55b2263b9f98ef6704340375f913b74ba9a0634945dffe3c5835ef2` |
| FOD apply | `0x682580..0x6826A0` | 288 | `a25d463c51d9c871c4c0e6b8e23f0ceba50c77b8df71fe63d39795ece71d83df` |
| compactor | `0x2935730..0x29359D2` | 674 | `c3b7483d452aa4ba63c747ff2a0db8d49c069296e45dddacdf0b9d33eb770ac6` |
| difference accessor | `0x29347A0..0x29347C1` | 33 | `bcd802fdbc99d626da0088a42b63ad0985711dce890d4bb469061a43133e0d76` |
| secondary/apply helper | `0x2934A70..0x2934A9A` | 42 | `ca51a3b80ae666385089e508ca69cfe9c15d39c038fc0f1f93f543bfa2c93fb1` |
| animation initializer scan | `0x2A53B20..0x2A53EDF` | 3,328 | `e6aac83c3a4086c45d94b080682d572824ba2f651faa4658561e8825f14fdf49` |

The four source signature checks also match in both images:
`hook_call_context`, `lookup_entry`, `difference_accessor`, and
`animation_table_ref`.

Running the unmodified verifier against the vendor image fails immediately at
its hash gate:

```text
ValueError: unexpected SHA-256:
E:\Workspaces\FO4\vendor\ghidra\inputs\f4\og\Fallout4.exe.unpacked.exe
```

This is evidence that the gate was not silently bypassed.

### Fixture contents

The verifier does not load a PE into Windows and does not execute the game
module's imports or entry point. It maps selected read/execute slices into
Unicorn with read-only code, then constructs synthetic data and scratch space.

Executed machine-code ranges are:

```text
0x683484..0x68357D  registration cap and registration loop
0x684010..0x6840C8  original native named lookup
0x682A90..0x682F44  primary DIFF application
0x683BE0..0x683C84  named apply
0x682580..0x68269F  FOD model-space apply
0x6845B0..0x6845B4  FOD helper called from the apply path
0x2935730..0x29359D1 DIFF compactor
0x29347A0..0x29347C0 primary difference-record accessor
0x2934A70..0x2934A99 secondary/STAT record accessor
```

Read-only constants are mapped at `0x2CEAEA0` (64 bytes), `0x2C48F30`,
`0x2C4B198`, `0x2C4B1F0`, and `0x2C48D60`. The fixed animation channel table is
replaced by a 54-entry synthetic table at `0x5A00F00`; the initializer is
scanned at `0x2A53B20` for 54 names. The scan returns 54 unique names, beginning
`BrowSqueeze` and ending `LookRight`.

Synthetic/host objects include:

- A chargen head object and 271-record difference table.
- A custom ID list with capacity 512, populated by the real registration loop.
- 54 animation-name entries built from extracted names.
- A temporary read object and a copy shim.
- A FOD object with a destination vertex buffer and 64-byte guard bands.
- A host-compiled `hme_test_bridge.dll` that calls the exact released
  `FindNamedOverflow` header implementation.

The verifier models the released adapter's original-first convention at
`AFTER_LOOKUP = 0x683C20`: if the real native lookup returns null, it inserts
the bridge-produced record index into `RAX`. It does **not** execute the F4SE
call-site patch, `LookupWithOverflow`, or a live resource loader.

### Historical claims

`engine_validation/results.json` is `HISTORICAL`. It reports:

- Two assets (`Chocolat_Headchargen.tri` and
  `Chocolat_Head_Outlinechargen.tri`), 271 records each.
- 176 native matches and 95 corrected high names per asset.
- `176 + 95 = 271`, hence the reported `271 + 271 = 542`.
- 54 fixed channel names checked per asset.
- 9 representative indices times 3 weights = 27 named FOD cases per asset,
  54 total.
- 271 unit-weight/oracle matches per asset.
- Two sequential contributions, indices 177 and 256 at weights 0.75 and 0.5.
- All named-case and float32 oracle errors are exactly `0.0`.
- `gameRun: false`.

Those claims cannot be rerun exactly because the locked image and both original
TRI assets are absent. The historical test bridge hash is
`50c75c7c0e7891273fa86002db02c93f8ce85c0517c94f437087c9dd18ddcf2b`;
the local MSVC 19.44 build is
`6617b83a94c7880d06da4a8544eec0323f33c3212b27d8e5c0a9a4e7c6233099`.
The README explicitly notes that compiler settings affect that hash.

## 4. Independent offline reproduction

### New actual-image manifest

The manifest `research-local/manifests/headmorphlimit-synthetic-repro.json`
uses the available vendor image:

- Image SHA-256:
  `c53500f71ae7e9151183a67010d7959831fa48d75327b8c7a2e825ce4ec382dd`
- Manifest SHA-256:
  `d0c5621052381dcf9cf3292566f0007fd78b2e4ca5993751215d22c92a1a805a`
- All image, header, bridge, and asset inputs are checked against exact
  SHA-256 values before use. No hash check was disabled.

Two synthetic FRTRI003 inputs were generated to exercise the machine code:

| Asset | Bytes | SHA-256 | Vertices | Triangles | Records |
|---|---:|---|---:|---:|---:|
| synthetic `Chocolat_Headchargen.tri` | 7,330,479 | `b2b90271f78ef5b9888094155b97aafadc1207c95778baf90216315e009f00d0` | 4,426 | 6,064 | 271 |
| synthetic `Chocolat_Head_Outlinechargen.tri` | 5,592,159 | `5146dad53110df77153f77a7ddb45e890743abe5526f0a9155df3d4efe120400` | 3,378 | 4,256 | 271 |

These are deliberately synthetic. They use names
`ferf_audit_morph_000` through `ferf_audit_morph_270`, not the original
Chocolat names. They reproduce the engine contract, not the original asset
content or historical hashes.

### Result matrix

| Check | Result |
|---|---|
| `overflow_cases.cpp` | 23/23 |
| Additional fallback/resource contract | 26/26 |
| Synthetic head native matches | 176/176 |
| Synthetic outline native matches | 176/176 |
| Synthetic head after fallback | 271/271 |
| Synthetic outline after fallback | 271/271 |
| Combined after fallback | 542/542 |
| Combined unit-weight oracle matches | 542/542 |
| Representative weight cases | 54/54 |
| Fixed animation-channel extraction | 54 per asset; extracted set disjoint from synthetic names (2/2 sets) |
| Sequential contributions | 2/2 |
| Destination guard checks | 2/2 |
| Compaction/run-count probes | 551/551 |
| Primary/secondary accessor probes | 12/12 |
| Weight-1 and representative float32 max error | 0.0 |

The synthetic run produced 271 matches for each asset and 542 total. The
historical 542 claim remains `HISTORICAL` because the original 9a14 image and
the d5e6/069b TRI files were not available; this result must not be cited as a
replay of those exact files.

### Engine contract reproduced

The actual compactor at `0x2935730` establishes:

- It processes complete groups of four vertices (`n & ~3`).
- For each group it computes `abs(int16 component * record.scale)` on all 12
  components.
- A group is retained if **any** of the 12 model-space values is at or above
  the threshold. It is discarded only if all 12 are strictly below.
- The observed threshold constant is float32 `0x3C23D70A` (0.01).
- A group whose scaled value is exactly 0.01 is retained. A value immediately
  below 0.01 is discarded. This is strict `<`, not `<=`.
- The remaining 1-3 tail vertices are copied regardless of the threshold.
- The run bytes encode retained/discarded four-vertex runs in signed chunks of
  at most 127 groups; run count is the number of emitted bytes.

Independent probe results:

| Probe | Engine result |
|---|---|
| 4 vertices, all components below 0.01 | retained 0, run count 1 |
| 4 vertices, all components equal 0.01 | retained 4, run count 1 |
| 4 vertices, all components above 0.01 | retained 4, run count 1 |
| 5 vertices: one discarded group plus one tail vertex | retained 1, run count 1 |
| 7 vertices: one discarded group plus three tail vertices | retained 3, run count 1 |
| 8 vertices: first group has one above-threshold component, second all below | retained 4, run count 2 |
| 8 vertices: first group all below, second has one above-threshold component | retained 4, run count 2 |
| 9 vertices: discard/keep with one zero tail group | retained 5, run count 2 |

For the two synthetic assets the engine and independent RLE/formula checker
matched on all 542 records:

- Head: retained counts 4,422 or 4,426; run counts 9-10; run-count sum 2,709.
- Outline: retained counts 3,374 or 3,378; run counts 7-8; run-count sum 2,167.
- Head index 254 used the float32 immediately below 0.01 and retained 4,422;
  index 255 used exactly 0.01 and retained 4,426.

The primary and secondary accessors were also executed directly:

```text
primary:
  count != 0: [table] + 0x38 * index
  count == 0: 0x38 * index

secondary:
  count != 0: [table + 0x18] + 0x30 * index
  count == 0: 0x30 * index
```

Concrete synthetic returns included `0x72002000`, `0x72002038`, and
`0x720057c8` for primary indices 0, 1, and 255 with count 8; secondary returns
included `0x72004000`, `0x72004030`, and `0x72006fd0`. The absolute bases are
fixture addresses; the stride and zero-count behavior are the relevant facts.

The fallback contract fixture additionally verified:

- index 175 is excluded; 176, 254, 255, 256, and 270 return their exact record
  identities;
- 176 logical records do not permit index 176; 177 records do;
- a low-index duplicate blocks a high duplicate, including when the low record
  is STAT or zero-packed;
- a fixed animation-channel name blocks a high record;
- first valid high duplicate wins; an empty high duplicate is skipped;
- count above capacity, null difference buffer, null table, null head, null
  name, and unknown names fail closed;
- the same name token in two different resource tables resolves to each
  resource's own high record.

## 5. Reproduction/falsification summary

| Claim/question | Result |
|---|---|
| Record stride is `0x38` | `VERIFIED_STATIC` and `VERIFIED_OFFLINE` through the 12 accessor probes |
| Primary accessor formula | `VERIFIED_OFFLINE` |
| Secondary accessor formula | `VERIFIED_OFFLINE` |
| 0.01 model-space group threshold | `VERIFIED_OFFLINE`; strict `<` for discard |
| Four-vertex grouping | `VERIFIED_OFFLINE`; any one of 12 components keeps the group |
| Tail 1-3 vertices retained | `VERIFIED_OFFLINE` |
| Packed versus model counts | `VERIFIED_OFFLINE`; packed count is retained vertices, model count is the full TRI vertex count |
| Run count | `VERIFIED_OFFLINE`; matches independent signed-RLE byte count |
| Indices 176/254/255/256/270 | `VERIFIED_OFFLINE`; exact record identity |
| Same-name different-resource behavior | `VERIFIED_OFFLINE`; local resource wins, no cross-resource pointer |
| Historical 271+271 / 542/542 | `HISTORICAL`; not replayed against the original assets |
| Historical 54/54 | `HISTORICAL`; synthetic suite produced 54/54 |
| Historical 2/2 sequential | `HISTORICAL`; synthetic suite produced 2/2 |
| Float32 oracle exactness | `HISTORICAL` for original assets; `VERIFIED_OFFLINE` with max error 0.0 on synthetic assets |
| Real-game validation | `UNKNOWN`; not performed |
| Realtime expression driver | Not claimed and not demonstrated; the audited path is CharGen DIFF lookup |

## 6. Blockers and risks

1. The historical research image and both original Chocolat TRI files are
   absent. The exact 9a14/d5e6/069b result cannot be independently replayed.
2. The claimed 0.3.0 release DLL and runtime ZIP are absent, so the release
   hash, loader contract, and packaged runtime cannot be verified.
3. The verifier's `AFTER_LOOKUP` hook is a host-side model of the adapter's
   original-first convention. It does not execute the real hook, trampoline, or
   F4SE resource-lifetime environment.
4. `FindNamedOverflow` assumes trusted loaded records for model/packed/run
   consistency. It validates name, type, packed count, count/capacity, and
   resource/native-collision rules, but not malformed geometry metadata.
5. The fixed animation table is synthetically rebuilt in the verifier. The
   plugin's install check verifies the code reference to the table but not its
   runtime contents; the 54-name extraction is image-static evidence.
6. The real hook has no proof of atomic failure recovery after a partially
   written trampoline; the source's fail-closed checks occur before the write.
7. The 54-channel animation dispatcher and realtime expression retargeting are
   outside the reproduced path. The source itself explicitly distinguishes the
   named chargen lookup from the animation dispatcher.

## 7. Reproduction commands and artifacts

The scripts are under `research-local/repro/` because the reference package has
no clear redistribution license. The public repository contains only this audit
and the generated public-safe inventory/documentation.

```powershell
$p = 'E:\Workspaces\FO4\projects\Fallout4ExpressionRetargetingFramework'
py -3.15 -B "$p\research-local\repro\probe_og_images.py"
py -3.15 -B "$p\research-local\repro\disasm_og.py"
py -3.15 -B "$p\research-local\repro\make_synthetic_assets.py"
& "$p\research-local\repro\out\overflow_cases.exe"
& "$p\research-local\repro\out\fallback_contract.exe"
py -3.15 -B "$p\research-local\repro\probe_compaction_contract.py"
py -3.15 -B "$p\research-local\repro\verify_og_manifest.py" `
  'E:\Workspaces\FO4\vendor\ghidra\inputs\f4\og\Fallout4.exe.unpacked.exe' `
  "$p\research-local\repro\assets" `
  "$p\research-local\repro\out\hme_test_bridge.dll" `
  "$p\research-local\repro\out\synthetic-results.json" `
  --manifest "$p\research-local\manifests\headmorphlimit-synthetic-repro.json"
```

The two MSVC fixtures were built with:

```powershell
$vc = 'D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
$ref = "$p\research-local\references\HeadMorphLimit_0.3.0"
$out = "$p\research-local\repro\out"
cmd.exe /d /s /c "call `"$vc`" >nul && cd /d `"$out`" && cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /utf-8 /MD /Fo:overflow_cases.obj /Fe:overflow_cases.exe `"$ref\source\tests\overflow_cases.cpp`""
cmd.exe /d /s /c "call `"$vc`" >nul && cd /d `"$out`" && cl /nologo /std:c++20 /EHsc /O2 /W4 /MT /LD /Fo:test_bridge.obj /Fe:hme_test_bridge.dll `"$ref\engine_validation\test_bridge.cpp`""
cmd.exe /d /s /c "call `"$vc`" >nul && cd /d `"$out`" && cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /utf-8 /MD /Fo:fallback_contract.obj /Fe:fallback_contract.exe `"$p\research-local\repro\fallback_contract.cpp`""
```

The unmodified verifier was also invoked against the available image to prove
the historical hash gate is active:

```powershell
py -3.15 -B "$ref\engine_validation\verify_og.py" `
  'E:\Workspaces\FO4\vendor\ghidra\inputs\f4\og\Fallout4.exe.unpacked.exe' `
  "$p\research-local\repro\assets" `
  "$out\hme_test_bridge.dll" `
  "$out\original-verify-output.json"
```

It exited with `ValueError: unexpected SHA-256` at the first image check.

The bridge and unit executables were built with MSVC 19.44.35230 using the
reference source unchanged; the generated objects are under
`research-local/repro/out/`. The engine replay has a 300-second manifest
deadline in addition to Unicorn's per-call time and instruction bounds; the
remaining probes are short synthetic checks.

Output artifacts:

- `research-local/repro/out/image-probe.json`
- `research-local/repro/out/og-disassembly.json`
- `research-local/repro/out/synthetic-results.json`
- `research-local/repro/out/compaction-contract.json`
- `research-local/repro/out/overflow-cases.txt`
- `research-local/repro/out/fallback-contract.txt`
- `research-local/manifests/headmorphlimit-synthetic-repro.json`
- `research-local/manifests/headmorphlimit-inventory.json`
