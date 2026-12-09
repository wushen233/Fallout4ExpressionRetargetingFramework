# FERF-01 — Native Dispatcher ABI

## ApplyMorphs

```cpp
using ApplyFaceGenMorphs = void (*)(
    void* morphData,
    std::uint32_t count,
    std::uint32_t* indices,
    float* weights,
    RE::BSTriShape* geometry);
```

Windows x64 register mapping:

| Argument | Register / stack |
|---|---|
| `morphData` | `RCX` |
| `count` | `EDX` |
| `indices` | `R8` |
| `weights` | `R9` |
| `geometry` | `[rsp+0x20]` |

Evidence:

OG `0x685DE9`–`0x685E13`:

```asm
0x685DE9  mov rcx, [rdi+0x20]
0x685DED  lea rax, [rsp+0x30]
0x685DF2  lea r9,  [rsp+0x110]
0x685DFA  sub rdx, rax
0x685DFD  mov rax, [rdi]
0x685E00  lea r8,  [rsp+0x30]
0x685E05  sar rdx, 2
0x685E09  mov [rsp+0x20], rax
0x685E0E  call 0x683C90
```

AE `0x6E8CB3`–`0x6E8CDB` has the identical shape. The return value is unused;
the function returns `void`.

## Capacity

- Batch wrapper: 54 indices and 54 weights. The frame is `0x1F0`; the arrays do
  not overlap and fit exactly below the frame boundary.
- Single wrapper: one index and one weight.
- ApplyMorphs itself does not impose its own visible array capacity; it trusts
  `count`. Do not pass more than 54 from the native batch path.

## Weight semantics

- Batch wrapper: `0 < weight <= 1.0`.
- FOD Evaluator: `-1.0 <= weight <= 1.0`, and only records with
  `record+0x08 == 0` (DIFF).
- NamedApply mode branch: weight range not yet independently proven.

## Geometry Evaluator

```cpp
using ApplyGeometryMorphs = void (*)(
    std::uint32_t count,
    const MorphRecord* const* records,
    const void* const* auxiliaryRecords,
    const float* weights,
    RE::BSTriShape* geometry);
```

Evidence at `0x682290` / `0x6E53F0`:

```asm
mov [rsp+0x18], r8     ; auxiliary records
mov [rsp+0x10], rdx    ; record pointer array
mov r14, r9            ; weights
mov rsi, rdx
mov ebp, ecx           ; count
...
mov rbx, [rsp+0xE0]    ; geometry from caller stack
test rbx, rbx
test rdx, rdx
test r9, r9
```

The evaluator rejects null geometry, null records, or null weights.

## Call-site fingerprints

| Runtime | Site | Bytes | Target |
|---|---|---|---|
| OG | `0x685E0E` | `E8 7D DE FF FF` | `0x683C90` |
| OG | `0x685EA2` | `E8 E9 DD FF FF` | `0x683C90` |
| AE | `0x6E8CDB` | `E8 A0 DC FF FF` | `0x6E6980` |
| AE | `0x6E8D62` | `E8 19 DC FF FF` | `0x6E6980` |

The diagnostic plugin verifies the real target displacement, not just the fact
that a byte is `E8`.
