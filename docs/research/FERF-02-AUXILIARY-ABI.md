# FERF-02 — Auxiliary Record ABI

Status: **VERIFIED_STATIC** on OG and both AE images. Runtime alignment is
**UNKNOWN**.

## Source

ApplyMorphs reads the auxiliary pointer source from `morphData+0x88`:

```asm
OG 0x683D90  mov rcx, [rdi+0x88]
AE 0x6E6A80  mov rcx, [rdi+0x88]
```

For each input channel:

```text
aux = morphData->auxiliary[original_channel]
```

The auxiliary output cursor advances once per input channel, even when the
record lookup fails:

```asm
OG 0x683DB4  add rsi, 8
AE 0x6E6A9E  add r15, 4
AE 0x6E6AA2  add r12, 8
```

The record and weight cursors advance only after a successful lookup.

## Alignment consequence

The native input sequence can therefore produce a compact record array whose
auxiliary array still contains entries for unresolved channels. This is a
potential alignment hazard. It is **not** declared a vanilla bug; it means FERF
must preserve the original mapping or explicitly build a new one.

Do not:

- compact auxiliary entries silently;
- reorder them;
- copy them without an original-channel map;
- assume one-to-one correspondence when unresolved channels exist.

## Branches

The Geometry Evaluator has:

| Branch | OG | AE |
|---|---:|---:|
| DIFF with auxiliary call | `0x68248C` | `0x6E55EB` |
| Auxiliary evaluator | `0x682F50` | `0x6E5EA0` |
| STAT/base-position call | `0x6824AF` | `0x6E5611` |

The DIFF auxiliary branch is gated by:

- auxiliary pointer non-null;
- feature/metadata flag;
- global feature flag.

The STAT branch reads base positions instead of DIFF deltas and must not be
generalized from the DIFF probe.

## First POC scope

The first validated POC may be restricted to:

- DIFF-only records;
- no complex auxiliary feature path;
- null auxiliary where the native call shape permits it;
- a single validated head part.

Any unsupported record type, auxiliary combination, or vertex domain must
return to full native passthrough.

## UNKNOWN

- exact meaning of the auxiliary feature data;
- whether mixed null/non-null auxiliary entries are valid for all callers;
- secondary record `0x30` auxiliary correspondence;
- lifetime of the auxiliary temporary buffer;
- whether any render path consumes the auxiliary data after ApplyMorphs.
