# FERF-02 — Dual-Runtime Reset and Evaluator Oracle

Status: **VERIFIED_OFFLINE_EXECUTION**. No game process was launched, no hook
was installed, and no runtime or visual result is claimed.

This report executes the real reset helper, both commit paths, `ApplyMorphs`,
the primary/secondary accessors, and the Geometry Evaluator on three local
images. The arithmetic oracle is independent NumPy code. The evidence files are
under ignored `research-local/repro/out/ferf02/`.

## Images and differences

| Image | SHA-256 | Runtime | Result |
|---|---|---|---|
| OG `de0d932e` | `de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1` | 1.10.163 `1.10.163.0` | executed |
| AE installed `fdcef37` | `fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8` | 1.11.240 `1.11.240.0` | executed |
| AE local `061c1ab3` | `061c1ab3738612dbc46d748f02c27795a1003501c90c15d1e649d8a07fcbbb4e` | 1.11.240 `1.11.240.0` | executed |

`fdcef37` is the Owner's installed AE copy at ignored
`research-local/binaries/ae/Fallout4.exe`. `061c1ab3` is the earlier local
FERF-01 copy. They are **not** whole-file identical, but their only byte
difference is the PE `AddressOfEntryPoint` field at file offsets
`0x1B0..0x1B3`:

| Image | AddressOfEntryPoint |
|---|---:|
| `fdcef37` | `0x4220310` |
| `061c1ab3` | `0x22BF680` |

All 24 executed code slices are byte-identical between the two AE images. The
entry-point difference does not affect any executed RVA. OG and AE are different
builds with different code generation and addresses; their executed fixtures
produced identical numerical outputs.

## Claimed-RVA verification

The reset/commit/record RVAs from `FERF-02A-B-RESET-AND-INJECTION.md` were
treated as hypotheses and checked against the local bytes. Every required
function slice exists, and all directly checked call edges resolve to the
expected targets:

| Role | OG RVA | AE RVA |
|---|---:|---:|
| Reset helper | `0x678E40` | `0x6DE390` |
| Extra-data lookup | `0x1B97A10` | `0x16BD5D0` |
| Base-position accessor | `0x6845B0` | `0x6E7360` |
| Normal commit | `0x1BC3540` | `0x16E4F60` |
| Feature commit | `0x1BC3650` | `0x16E5060` |
| Packed position writer | `0x1BC40C0` | `0x16E5AD0` |
| Geometry Evaluator | `0x682290` | `0x6E53F0` |
| DIFF apply | `0x682A90` | `0x6E58A0` |
| STAT/secondary blend | `0x6826B0` | inline in evaluator |
| `ApplyMorphs` | `0x683C90` | `0x6E6980` |
| Primary accessor | `0x29347A0` | `0x22BC070` |
| Secondary accessor | `0x2934A70` | `0x22BC300` |
| Dynamic -> temporary | `0x1D27930` | `0x1831580` |
| FP16 decode helper | `0x6945C0` | `0x6F4630` |
| Feature-flag read | `0x1BB1620` | `0x16D5B60` |

Representative executed-slice hashes:

| Slice | OG SHA-256 | AE SHA-256 |
|---|---|---|
| Reset helper | `25cf6fb2ddcb116012b2462af1a8d6d95fcf7bc59f8e941567b45aaaaa05b1da` | `796bfda1e0643d91716a42b7c2aef73ac2c76eb25bd2b3c706a765b3571bfb96` |
| Normal commit | `fdb249bb3329c2c2920ea0e90c9fd2209faf8b49f91da44d6bb78912db3cac3c` | `202547c4e00d6c7acd678b891b4c950317c6fcb99255d4af175a12c24f52cdcd` |
| Feature commit | `8376d27728ea3e92f6ad303f2cdb728185494c87a7a6078ddf222ea22c434aab` | `1815d493951799a33741758587063e2bb0f04f2faa833d3ea7f745c18194ffc6` |
| Geometry Evaluator | `b5bec604d804b66e490f541b513752425e93c26a89fc3d7e8ac506741a6ae670` | `768bc33f238984bfbe1bf894a83bf6d383c90197661186d9250eccec8b6df9af` |
| `ApplyMorphs` | `6873bc9004eabaf96d46c357ed4ea4b03f539924bd3606976bf83bd86b0780b8` | `9255f36d5ce5e53360ba22613312cdf81cd5e5e3a7f849c9b2ef8099c57fcc4b` |
| Primary accessor | `bcd802fdbc99d626da0088a42b63ad0985711dce890d4bb469061a43133e0d76` | same |
| Secondary accessor | `ca51a3b80ae666385089e508ca69cfe9c15d39c038fc0f1f93f543bfa2c93fb1` | same |
| Base accessor | `0c6b8858e139e1a255688dfc8b1fca61c89ccea689e8da8bcd4276a9918f1dbe` | same |
| Feature-flag read | `608244d03d0488ed1781a44e937a6f7a9305d976063fa634197e6fcf04f90527` | same |

The complete per-image slice table and all checked call edges are in
`offsets.json`. There are 14 checked edges for OG and 13 for AE; all pass.

## What was executed and what was stubbed

Real image code executed:

- reset helper, fixed-name extra-data lookup, name hash/dereference, map find,
  and base-position accessor;
- normal commit, feature commit, and the packed FP16 position writer;
- Geometry Evaluator, DIFF apply, STAT/secondary blend, dynamic-to-temporary
  conversion, and FP16 decode;
- `ApplyMorphs`, primary accessor, and secondary accessor;
- trivial temporary-object constructor/destructor;
- map lock/unlock wrappers (with only the thread-id call slot replaced).

Stubbed dependencies:

- allocator context, holder allocation, raw allocation, free;
- geometry lock/unlock at `geometry+0x178`;
- AE map reference/lifetime adjustment;
- thread-id and switch-to-thread runtime slots;
- temporary-holder destruction;
- `memset` (implemented as a byte-fill primitive);
- OG feature-commit 4-byte auxiliary copy slot (the static image's call target
  is a `memcpy_s` name record rather than a directly executable address; a
  4-byte copy primitive was supplied);
- synthetic geometry vtable slot `+0x58`, which returns the fixture geometry.

The reset commit, DIFF/STAT arithmetic, and position vertex copy being proven
were not stubbed. The OG auxiliary-clear result has the `memcpy4` caveat above;
AE executes the inline 4-byte auxiliary copy. Position commits are real on both.

## Fixture shape

Each geometry is a synthetic `BSTriShape`-like object with:

```text
geometry+0x148 = feature-flag object
geometry+0x150 = 0x30 (12-byte position stride; feature auxiliary offset 8
                  encoded as 0x2000000030 when the aux copy is enabled)
geometry+0x164 = 4 vertices
geometry+0x178 = lock state
geometry+0x180 = dynamic vertex pointer
```

The dynamic buffer stores four vertices of three FP16 positions, two padding
bytes, and a 4-byte auxiliary field. The base buffer stores the same four
vertices as float32. Guard bands surround the dynamic buffer, base buffer,
records, payloads, index arrays, and auxiliary allocation.

The extra-data name and map are synthetic objects shaped so the real lookup
code runs: the global fixed-name handle points to a synthetic string chain, and
the map contains one matching entry whose `+0x18` field is the base pointer.
The real fixed-name string and real resource ownership are not established.

Every emulator call is bounded to 20,000,000 instructions and 10 seconds. A
budget hit, unmapped access, or guard change fails the case; no case was skipped
for a budget or guard failure.

## Case matrix

Each image ran the same 24 cases. Each case can contain several checks.

| Image | Cases | Checks |
|---|---:|---:|
| OG `de0d932e` | 24/24 PASS | 106/106 |
| AE `fdcef37` | 24/24 PASS | 106/106 |
| AE `061c1ab3` | 24/24 PASS | 106/106 |
| **Total** | **72/72 PASS** | **318/318** |

Covered cases:

- reset normal commit, null-interface early return, null-extra-data early
  return, no-reset weight-zero control;
- reset+DIFF weights `0, 0.375, 0.5, 0.75, 1.0`;
- reset `0 -> 1 -> 0`, no-reset `0 -> 1 -> 0`, repeated same weight with and
  without reset, changing weights with reset;
- native `ApplyMorphs` primary record, zero-resolved-record batch,
  native+secondary batch, native+synthetic-custom batch;
- primary ordinal `175`, secondary ordinals `176` and `254`;
- two HeadParts with the same channel/record name;
- vertex-domain rejection, null auxiliary array, mixed unresolved auxiliary
  alignment;
- normal feature commit, auxiliary-gated feature commit, FP16 quantization and
  reset/no-drift.

## Required sequence evidence

### Reset commit

With a nonzero base, the real normal commit wrote the base positions into the
dynamic buffer exactly as FP16:

```text
base[0] float32   -> dynamic[0] half
(0.1001, -0.2002, 0.3003) -> (0.10009765625, -0.2001953125, 0.30029296875)
```

All 12 position components matched the independent NumPy FP16 oracle exactly.
The normal commit preserved the auxiliary bytes. The maximum base quantization
error was `1.2505e-4`, or `0.1968` of the local FP16 half-spacing. Twenty
repeated resets produced byte-identical dynamic buffers.

The feature commit path also wrote the same base positions. With the auxiliary
offset set to byte 8 and the feature flag selecting that path, the four
auxiliary dwords were cleared to zero. A second feature run with the auxiliary
copy gated off left them unchanged. The OG auxiliary-clear copy uses the
`memcpy4` caveat described above; AE uses the inline copy.

### Early returns and no-reset controls

Both early-return variants produced **zero commit calls** and left the prior
dynamic state byte-identical:

- virtual interface `+0x58` returned null;
- geometry `+0x20` extra-data map was null.

Without a reset, a weight-0 evaluator call also left the prior dynamic state
unchanged. A no-reset `0 -> 1 -> 0` sequence ended at the weight-1 result, not
at the base. A second no-reset weight-1 call accumulated again. These are the
negative controls that make the reset evidence meaningful.

### Reset then DIFF weights

Starting from the reset base, DIFF evaluations at the requested weights matched
the NumPy oracle exactly. Representative vertex-0 X values:

| Weight | Dynamic X |
|---:|---:|
| 0 | 0.10009765625 |
| 0.375 | 0.47509765625 |
| 0.5 | 0.60009765625 |
| 0.75 | 0.85009765625 |
| 1.0 | 1.099609375 |

Reset before each step produced `0 -> 1 -> 0` as `base -> base+delta -> base`.
Ten repeated reset+same-weight runs produced one identical output. Changing
weights with reset also matched the per-weight oracle; no accumulation remained.

### Native record batches

The real `ApplyMorphs` resolved records through the native 54-pair channel map
and primary/secondary accessors:

| Case | Observed |
|---|---|
| primary DIFF at weight 0.5 | one evaluator call, one record, vertex-0 X `0.60009765625` |
| zero resolved records, source weight 0.75 | evaluator not called; dynamic unchanged |
| primary + secondary STAT in one batch | one evaluator call, two records/weights |
| native + synthetic custom primary | one evaluator call, two records; both deltas applied |
| primary ordinal `0xAF` (175) | resolved through primary accessor; expected delta applied |
| secondary ordinal `0xB0` (176) | resolved through secondary accessor; STAT blend applied |
| secondary ordinal `0xFE` (254) | resolved through secondary accessor |

The secondary/STAT observation corrects a plausible reverse reading of the
record fields. For a type-1 record:

```text
record+0x10 = base source offset
record+0x18 = destination vertex index array
record+0x28 = run count
stride      = 0x30 (secondary accessor)
```

The blend is:

```text
temp[ destination[i] ] += weight * (base[offset+i] - base[destination[i]])
```

Thus a record with `indices=[1]`, `offset=0`, weight `0.75` moves vertex **1**
toward vertex 0; it does not move vertex 0 toward vertex 1. Both OG
`0x6826B0` and the AE inline evaluator produced the same result. The synthetic
secondary record only proves this type-1 path and the `0x30` stride dispatch;
the complete real secondary-record ABI remains `UNKNOWN`.

### HeadPart isolation, vertex domain, and auxiliary alignment

Two synthetic HeadParts used the same channel name and the same record-name
qword but separate tables and different deltas. Each `ApplyMorphs` call resolved
its own record pointer and matched its own oracle; the outputs differed. This
supports resource-local resolution and rejects a global name-to-record map.

A DIFF record with `modelVertexCount=8` on the 4-vertex geometry was rejected:
the evaluator was entered but made no position change.

With a null auxiliary source array, `ApplyMorphs` passed a null entry to the
evaluator. With a mixed case:

```text
input channels = [5 (unresolved), 0 (resolved)]
aux[5] = A0, aux[0] = A1
resolved records = [R0], weights = [0.25]
evaluator auxiliary array = [A0]
```

The auxiliary cursor advanced for the unresolved channel while the record and
weight cursors did not. The evaluator therefore received `A0`, not `A1`. This
confirms the static alignment hazard for this mixed case. With the tested DIFF
record and ordinary feature flag, the auxiliary pointer was not consumed
numerically, so this is an observed routing hazard, not a demonstrated live
vanilla failure.

### FP16 quantization and drift

All final dynamic positions were compared by exact FP16 bit pattern to an
oracle that starts from the FP16 base and applies the same float32 arithmetic
before the final FP16 commit. The maximum reset quantization error was
`1.2505e-4` (`0.1968` half-spacing). Ten reset+weight-1 evaluations and twenty
plain resets were byte-identical. No drift was observed after a reset.

## OG/AE equivalence

All 24 cases produced identical output bit patterns on all three images. The
manifest's `imageEquivalence` section reports equality for every case and every
recorded output. The two AE images share all executed slices byte-for-byte; the
only whole-file difference is the entry-point field. OG differs in code
generation and addresses but matches numerically on the fixtures.

## Unknowns and limits

- **UNKNOWN:** real game scheduling, thread affinity, lock ownership, resource
  lifetime, object generation, and render submission. No game process was run.
- **UNKNOWN:** the AE evaluator's feature/auxiliary branch with non-null
  auxiliary records. The reset feature-commit path was executed; that is not the
  same as the evaluator auxiliary-record path.
- **UNKNOWN:** the complete real secondary-record ABI. Only the synthetic
  type-1 STAT path with the documented `0x30` stride was exercised.
- **UNKNOWN:** the real fixed extra-data name, real map contents, and real
  resource owner. The lookup code is real; the objects are synthetic.
- **CAVEAT:** the OG feature-commit auxiliary copy uses a 4-byte primitive for a
  static `memcpy_s`-name slot. Position copying remains real; AE uses an inline
  copy.
- **UNKNOWN:** whether all resolved/unresolved auxiliary combinations encountered
  in a live resource match the tested mixed case.
- **NOT CLAIMED:** any hook installation, in-game visual result, save lifetime,
  or runtime version behavior outside the executed local images.

## Reproduction

```powershell
cd E:\Workspaces\FO4\projects\Fallout4ExpressionRetargetingFramework
py -3.15 -B research-local\repro\ferf02_dual_runtime_oracle.py --images all
```

Environment: Python `3.15.2`, Unicorn `2.1.4`, NumPy `2.5.5`, pefile
`2024.8.26`, capstone `5.0.7`. The generated manifest records the source HEAD
at run time (`e12409942d3f41007c5a2c5adb882d51b44b7f3c`).

Outputs:

```text
research-local/repro/out/ferf02/manifest.json
research-local/repro/out/ferf02/offsets.json
research-local/repro/out/ferf02/og-de0d932e.results.json
research-local/repro/out/ferf02/ae-fdcef37.results.json
research-local/repro/out/ferf02/ae-061c1ab3.results.json
research-local/repro/out/ferf02/commands.txt
```

Scripts:

```text
research-local/repro/ferf02_fixture.py
research-local/repro/ferf02_dual_runtime_oracle.py
```

`research-local/` is ignored by Git. The repository does not contain the game
executables or the generated result files.
