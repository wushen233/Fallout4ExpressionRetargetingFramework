# FERF-01: OG Geometry Evaluator Stable-Basis Probe

> FERF-02 update: the native reset/commit chain was subsequently located and
> executed offline. See `FERF-02-RESET-CONTRACT.md` and
> `FERF-02-DUAL-RUNTIME-ORACLE.md`. This FERF-01 document remains the negative
> proof that the evaluator itself is additive.

## Verdict

`VERIFIED_OFFLINE`: within OG `0x682290` and its normal commit path, the
evaluator does not use a stable CharGen/FOD basis. It reads the current
`geometry+0x180` vertex buffer into a temporary buffer, adds the weighted DIFF
delta there, and copies the temporary buffer back to `geometry+0x180`.

It does not reset or subtract the previous dynamic result. Therefore repeated
absolute-weight calls accumulate. In the probe, starting from zero and using a
DIFF with `+1.0 X` at scale `1.0`:

```text
weight 0 -> 0, 0, 0, 0
weight 1 -> 1, 1, 1, 1
weight 0 -> 1, 1, 1, 1
weight 1 -> 2, 2, 2, 2
weight 1 -> 3, 3, 3, 3
```

Starting from `0.5` produced `1.5` for one weight-1 call. Weight 0 is therefore
not a neutral restore; it leaves the prior dynamic result untouched.

The only unresolved part is whether a caller outside `0x682290` independently
restores `geometry+0x180` before invoking it. No such restoration or FOD/base
substitution exists in the path analyzed here.

## Scope and environment

- Image: `E:\Workspaces\FO4\vendor\ghidra\inputs\f4\og\Fallout4.exe.unpacked.exe`
- Image SHA-256:
  `c53500f71ae7e9151183a67010d7959831fa48d75327b8c7a2e825ce4ec382dd`
- Version: `1.10.163.0`
- Python: 3.15.2
- Unicorn: 2.1.4
- NumPy: 2.5.5
- No game process was launched. This is a synthetic offline probe.

The primary Owner-recorded OG image is `de0d932e…`. The two OG images differ
only at file offsets `0x1480ABB` and `0x1480B7B`, far below every executed
helper RVA. The evaluated `0x682290..0x68256C` slice is byte-identical between
the images (SHA-256 `b5bec604d804b66e490f541b513752425e93c26a89fc3d7e8ac506741a6ae670`),
so the probe result applies to the recorded OG identity as well.

All addresses below are RVAs relative to image base `0x140000000`. The requested
VA/RVA pairs are:

| VA | RVA |
|---|---|
| `0x141BC3460` | `0x1BC3460` |
| `0x141D27930` | `0x1D27930` |
| `0x141BB1620` | `0x1BB1620` |
| `0x141B13F70` | `0x1B13F70` |
| `0x141D27F50` | `0x1D27F50` |
| `0x141BC3540` | `0x1BC3540` |
| `0x141BC3650` | `0x1BC3650` |

## Static data flow

### Function entry and argument model

`0x682290` is called by the non-FOD branch of the named apply function at
`0x683C5A`. The call setup observed there is:

```text
RCX = 1                         // record count
RDX = &record_pointer           // one record pointer
R8  = 0                         // optional source array, not used by this call
R9  = &weight                   // one float weight
[RSP+0x28] = geometry           // fifth argument
```

Inside `0x682290` the fifth argument is read into `RBX` at `0x6822A3`. The
function obtains the geometry's vertex data through `0x1BC3460`, allocates a
12-bytes-per-vertex temporary buffer, and loops over the record/weight arrays.
It does not receive an FOD object, base-mesh pointer, or neutral vertex buffer
as an argument in the named call. The named call passes `R8=0`; the optional
`R8` array path at `0x682430` is not part of this probe.

### Named helper roles

| Address | Evidence | Role | Status |
|---|---|---|---|
| `0x1BC3460` | `add rcx,0x178`; call `0x244D0`; `mov rax,[rbx+0x180]` | Acquires the geometry lock and returns the current `geometry+0x180` vertex-buffer pointer. | `VERIFIED_STATIC` |
| `0x1D27930` | Three calls to `0x6945C0` with `RCX=temp`, `R8=dynamic+offset`, `RDX=0xC`, `R9=stride`, `[RSP+0x20]=numVertices`. `0x6945C0` writes `[dest]` from `[source]`. | Decodes/copies the current dynamic vertex stream into the temporary 12-byte-per-vertex float buffer, at component offsets `+0`, `+2`, and `+4`. | `VERIFIED_STATIC` and `VERIFIED_OFFLINE` |
| `0x1BB1620` | `mov rax,[rcx+0x148]`; null check; `mov rax,[rax]` | Reads a feature/metadata qword from the object referenced by `geometry+0x148`. It does not return a vertex buffer or base pointer. | `VERIFIED_STATIC`; exact field semantics `INFERRED` |
| `0x1B13F70` | Call site `0x6823A2`: `RCX=allocator context`, `RDX=4*numVertices`, `R8=8`; return stored in `[RSP+0x40]`. No geometry or source pointer is passed. | Allocates an auxiliary buffer. It cannot be the geometry/base source because no source pointer reaches it. | `VERIFIED_STATIC` call contract; allocator internals `INFERRED` |
| `0x1D27F50` | Call site `0x6823F4`: `RCX=auxiliary buffer`, `R8=dynamic+offset`, `R9=stride`; function sets `r10=RCX`, reads source through `rdi=R8`, writes floats to `[r10]`. | Fills the auxiliary feature buffer from the dynamic stream. It is not a FOD/base read. | `VERIFIED_STATIC` for direction; field meaning `INFERRED` |
| `0x682A90` | `mulss xmm9,[record+0x28]`; `addps`/`addss` into the temporary buffer | Adds `weight * record.scale * DIFF` to the temporary vertices. It does not replace from a base. | `VERIFIED_OFFLINE` |
| `0x1BC3540` | `r15=RDX` (temp); `rdi=[geometry+0x180]`; three `0x1BC40C0` calls with `RCX=dynamic`, `R8=temp` | Normal commit: temporary float vertices -> live `geometry+0x180` packed vertices. | `VERIFIED_STATIC` and `VERIFIED_OFFLINE` |
| `0x1BC3650` | `r13=RDX` (temp); `r12=[geometry+0x180]`; copies temp through `0x1BC40C0`; optional `rdi` auxiliary stream is also copied to dynamic | Feature-path commit: temporary vertices -> live dynamic vertices, plus optional auxiliary data -> dynamic. No base substitution. | `VERIFIED_STATIC` |
| `0x1BC40C0` | Reads float dwords from source and writes packed 16-bit values to destination | Float-to-packed conversion used by both commit functions. | `VERIFIED_STATIC` |

The final branch is visible at `0x6824EE`:

```text
0x6824EE  cmp byte ptr [rsp+0xe0], 0
0x682514  je 0x682525
0x68251E  call 0x1BC3650      // feature path
0x682528  call 0x1BC3540      // normal path (from 0x682525)
```

Both branches receive `RDX = R12`, the temporary buffer. Neither branch receives
an FOD/base vertex pointer.

### Data-flow result

The observed and statically identified sequence is:

```text
geometry+0x178 lock
    -> geometry+0x180 current dynamic buffer
    -> 0x1D27930 decode current dynamic into temp
    -> 0x682A90 add weighted DIFF to temp
    -> 0x1BC3540 or 0x1BC3650 copy temp back to geometry+0x180
```

No operation in this path reads from a separate stable base, FOD source, or
neutral mesh and replaces the dynamic buffer. The feature path's auxiliary
buffer is derived from the same dynamic stream and is optionally copied back
to the same dynamic buffer.

## Offline probe

### Probe object and record

The probe constructed a synthetic BSTriShape-like object:

```text
geometry+0x148 = extra feature object (zero flag)
geometry+0x150 = 0x30      (stride derivation -> 12 bytes)
geometry+0x164 = 4         (numVertices)
geometry+0x178 = lock state
geometry+0x180 = dynamic vertex buffer
```

The dynamic buffer contained four vertices of three half-float components,
followed by the remaining half-float fields. One DIFF record was used:

```text
type               = 0
scale              = 1.0
packedVertexCount  = 4
modelVertexCount   = 4
runCount           = 1
payload            = four [1, 0, 0] int16 deltas + one positive run byte
weight             = 0, 1, 0, 1, 1 (sequence)
```

Guard bands were placed around both the dynamic and temporary buffers.

### Executed and stubbed ranges

Executed real image code:

```text
0x682290  geometry evaluator
0x1D27930 dynamic -> temp conversion
0x6945C0  half-float decode helper
0x1BC3460 lock + dynamic pointer read
0x1BC3540 normal temp -> dynamic commit
0x1BC40C0 float -> packed dynamic writer
0x1BB1620 feature flag read
0x1B16C20, 0x1B16CE0 trivial temporary object ctor/dtor
```

Stubbed helpers:

```text
0x1B0E470  allocator-context getter
0x1B0ECC0  temporary allocation holder
0x244D0    lock acquire
0x1B14580  temporary free
0x1B0ED40  holder destruction
0x1BC3490  lock release
```

These stubs affect allocation, locking, and lifetime only. The temp buffer was
still supplied to the real `0x1BC3540`/`0x1BC40C0` commit code, and the lock
stub did not alter vertex bytes. `0x1B0E470`'s returned context is overwritten
or unused in the normal path.

Not executed:

```text
0x1B13F70
0x1D27F50
```

The probe set the extra-feature flag to false, so the feature/auxiliary branch
was not entered. Their roles above are based on static call-site arguments and
the called function's read/write directions; the true-path auxiliary copy is
not independent runtime evidence.

### Results

`VERIFIED_OFFLINE` output:

| Call | Weight | Dynamic X for four vertices |
|---|---:|---|
| initial | - | 0, 0, 0, 0 |
| 1 | 0.0 | 0, 0, 0, 0 |
| 2 | 1.0 | 1, 1, 1, 1 |
| 3 | 0.0 | 1, 1, 1, 1 |
| 4 | 1.0 | 2, 2, 2, 2 |
| 5 | 1.0 | 3, 3, 3, 3 |

With another initial dynamic buffer containing `0.5` for all components, one
weight-1 call produced `1.5` for all X components. The guard bands remained
intact.

Interpretation:

- The source of the temporary buffer is the current dynamic buffer.
- A weight-0 call is an additive no-op, not a neutral reset.
- Repeated weight-1 calls accumulate.
- The result depends on the prior dynamic buffer contents.
- No FOD or stable-base source is substituted in the executed normal path.

## What remains unproven

- `UNKNOWN`: whether a caller outside `0x682290` resets `geometry+0x180` before
  each expression update. The evaluator itself does not.
- `UNKNOWN`: the optional `R8` array path at `0x682430` and the type-1 STAT
  branch at `0x6826B0`; neither was exercised by the one-DIFF named-call
  fixture.
- `UNKNOWN`: actual game scheduler/resource lifetime and whether multiple
  systems write the same dynamic buffer between calls.
- `INFERRED`: the exact semantics of the auxiliary feature data filled by
  `0x1D27F50` and written by `0x1BC3650`; the direction is static, the
  feature-path result was not executed.
- `UNKNOWN`: AE `0x6E53F0` behavior. This probe covers OG only.
- `UNKNOWN`: real-game visual result; no game process was launched.

## Reproduction commands and artifacts

```powershell
$p = 'E:\Workspaces\FO4\projects\Fallout4ExpressionRetargetingFramework'
py -3.15 -B "$p\research-local\repro\disasm_stable_basis.py"
py -3.15 -B "$p\research-local\repro\probe_geometry_basis.py"
```

Outputs:

- `research-local/repro/out/stable-basis-disasm.json`
- `research-local/repro/out/geometry-basis-probe.json`
- `research-local/repro/out/geom-682290-disasm.txt`
- `research-local/repro/out/geom-helper-detail.txt`

Relevant function identities:

| Function | Bytes | SHA-256 |
|---|---:|---|
| `0x682290` | 733 | `b5bec604d804b66e490f541b513752425e93c26a89fc3d7e8ac506741a6ae670` |
| `0x1D27930` | 129 | `b770977f38d486077d6ab09256e00ebb6de5ef3af88f1d9d8c355e34dd4e8869` |
| `0x6945C0` | 158 | `5acea3f76dd418ee9832b1758373f7434703104f5ce8c94834e2fdc3b57a7d5d` |
| `0x1BC3460` | 36 | `8b1cd436c61ca15212fd1fa25b67786b26a68ed866c05e93c42304afb50179f8` |
| `0x1BB1620` | 16 | `792f143126dafcd4da76234d3a3bdc5f5c7f1452ce4dc43451a84eaec46f81d3` |
| `0x1D27F50` | 439 | `d49eb5e019e35c5e0ff9460fd4d8349f1415dcc0f04f79ddc7d46bbe84cbd1a9` |
| `0x1BC3540` | 252 | `fdb249bb3329c2c2920ea0e90c9fd2209faf8b49f91da44d6bb78912db3cac3c` |
| `0x1BC3650` | 439 | `c1f079bdee00c1320ed69b22b5dcc1ff086beea74c71443709c50eb0a3658959` |
| `0x1BC40C0` | 761 | `7089fb7bdacd361822e8a2e46d0697dd2b7a1a64f860a412a75dc340a1a017e5` |
