# FERF-02 — Native Dynamic-Vertex Reset Contract

Status: **VERIFIED_STATIC** on the three available images. No runtime or
Unicorn execution is claimed in this document.

## Images

| Label | SHA-256 | Version |
|---|---|---|
| OG | `de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1` | `1.10.163.0` |
| AE installed | `fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8` | `1.11.240.0` |
| AE local FERF-01 copy | `061c1ab3738612dbc46d748f02c27795a1003501c90c15d1e649d8a07fcbbb4e` | `1.11.240.0` |

The installed AE copy is now stored at
`research-local/binaries/ae/Fallout4.exe` and is git-ignored. The two AE files
have identical reset/commit call bytes and targets at every site below.

## Update loop

| Role | OG | AE |
|---|---:|---:|
| Head-part update loop | `0x685A60` | `0x6E86F0` |
| Entry from animation update | `0x6861D2` | `0x6E90B3` |
| Other direct caller, `DL=1` | `0xD39740` | `0xC348C0` |
| Loop count | `node+0x132` | `node+0x132` |
| Node array | `node+0x128` | `node+0x128` |
| Resolve shape | virtual slot `+0x50` | virtual slot `+0x50` |
| Resolve morph data | `0x687D80` | `0x6EA7B0` |

The loop is not an unconditional per-frame reset. The observed state inputs are:

| Input | Role |
|---|---|
| `DL` / low byte of second argument | force-reset request |
| `node+0x17C` bit 0 | first reset request |
| `node+0x17C` bit 7 | distance/LOD-related skip input |
| `node+0x17D` bit 0 | second reset request / cleanup flag |
| animation data `+0x2D8` | dirty byte used by the animation caller |
| local `didReset` byte at `[rsp+0x4C]` | first-reset attempt marker |

OG evidence:

```asm
0x685A6B  movzx eax, word ptr [rcx + 0x132]
0x685A76  movzx ebp, byte ptr [rcx + 0x17D]
0x685A88  and   bpl, 1
0x685A8C  movzx r12d, dl
0x685B3E  test  r12b, r12b
0x685B41  jne   first_reset
0x685B43  test  byte ptr [rbx + 0x17C], 1
0x685B4A  je    after_first_reset
```

AE evidence is the same sequence at `0x6E86FB`, `0x6E870C`, `0x6E8717`,
`0x6E871F`, `0x6E87DC`, and `0x6E87E1`.

After the first reset call, both runtimes:

```asm
and word ptr [node+0x17C], 0xFFFE
mov didReset, 1
```

This marks an **attempt**, not proof that the helper committed. The helper can
return early.

The second reset path is:

```asm
test bpl, bpl              ; node+0x17D bit0
je   dispatch_or_skip
test didReset, didReset
jne  dispatch_or_skip
call reset_helper
mov  didReset, 1
```

The later distance branch can skip the batch even after a reset:

```asm
movzx eax, byte ptr [node+0x17C]
shr   al, 7
test  al, 1
je    dispatch_batch
test  bpl, bpl
jne   dispatch_batch
comiss distance, threshold
jbe    skip_batch
```

## Reset helper

| Role | OG | AE |
|---|---:|---:|
| Reset helper | `0x678E40` | `0x6DE390` |
| First CALL | `0x685B56` | `0x6E87F4` |
| Second CALL | `0x685BC8` | `0x6E886A` |
| Extra-data lookup | `0x1B97A10` | `0x16BD5D0` |
| Base-position accessor | `0x6845B0` | `0x6E7360` |
| Normal commit CALL | `0x678F68` | `0x6DE47E` |
| Normal commit helper | `0x1BC3540` | `0x16E4F60` |
| Feature commit CALL | `0x678F25` | `0x6DE456` |
| Feature commit helper | `0x1BC3650` | `0x16E5060` |

The helper prologue is identical on OG and AE:

```text
48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 30 48
```

It:

1. calls virtual slot `+0x58` on the shape;
2. looks up a fixed extra-data object using the shape and the name object at
   OG `0x5A00EF0` / AE `0x3216E00`;
3. reads a base-position pointer through the extra data accessor
   (`extra+0x18`);
4. selects the feature commit when the shape metadata flag is set, otherwise
   the normal commit;
5. calls the commit helper with the shape, base pointer, and auxiliary flag.

The helper returns early when the interface or extra data is null. The loop's
`didReset` flag therefore cannot be used as a commit token.

## Commit helpers

Normal commit:

| Runtime | Helper | Prologue | CALL site | Target |
|---|---|---:|---|---:|
| OG | `0x1BC3540` | same as ApplyMorphs | `0x678F68` | `0x1BC3540` |
| AE | `0x16E4F60` | same | `0x6DE47E` | `0x16E4F60` |

Feature commit:

| Runtime | Helper | Prologue | CALL site | Target |
|---|---|---:|---|---:|
| OG | `0x1BC3650` | `48 8B C4 44 88 48 20 41 56 48 83 EC 50 48 89 68` | `0x678F25` | `0x1BC3650` |
| AE | `0x16E5060` | same | `0x6DE456` | `0x16E5060` |

The commit helpers write the base-position pointer into the geometry's dynamic
buffer under the geometry lock at `geometry+0x178`, using
`geometry+0x180` and `geometry+0x164`. This is the only observed point where
the additive Geometry Evaluator's destination is reset from a base source.

## State labels

Use these states in diagnostics and future hooks:

| State | Evidence required |
|---|---|
| `RESET_REQUESTED` | force bit or node flag observed |
| `RESET_ENTERED` | reset helper CALL actually taken |
| `RESET_COMMITTED` | a commit helper CALL returned after a base-to-dynamic write |
| `RESET_SKIPPED` | request path not taken or helper early-returned |
| `BATCH_DISPATCHED` | head batch wrapper CALL taken |
| `BATCH_SKIPPED` | distance/flags branch taken before the wrapper |

`RESET_ENTERED` is not `RESET_COMMITTED`. A reset CALL can occur and still
leave the dynamic buffer unchanged.

## Hook compatibility

| Runtime | Site | Target | Form |
|---|---|---:|---|
| OG | `0x685B56` | `0x678E40` | `E8 32 E5 FF FF` |
| OG | `0x685BC8` | `0x678E40` | `E8 73 32 FF FF` |
| AE | `0x6E87F4` | `0x6DE390` | `E8 97 5B FF FF` |
| AE | `0x6E886A` | `0x6DE390` | `E8 21 5B FF FF` |

Read-only observer may wrap these CALLs and the two commit CALLs. It must not
assume that returning from the reset helper means a commit occurred.

## Remaining UNKNOWN

- Exact ordering between multiple head parts and shared dynamic buffers.
- Thread affinity and whether a render thread can observe the intermediate
  state.
- Whether any path outside the head-part loop calls the commit helpers.
- Real-game reset frequency for the current test profile.

These are G4/G5 runtime questions.
