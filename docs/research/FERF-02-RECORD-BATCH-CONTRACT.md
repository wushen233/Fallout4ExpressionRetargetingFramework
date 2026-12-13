# FERF-02 — Native Record Batch Contract

Status: **VERIFIED_STATIC** on OG and both AE images. No runtime execution is
claimed.

## ApplyMorphs input

```cpp
void ApplyMorphs(
    void* morphData,
    std::uint32_t count,
    std::uint32_t* indices,
    float* weights,
    RE::BSTriShape* geometry);
```

The native batch wrapper filters `0 < weight <= 1.0` and passes at most 54
indices and 54 weights. ApplyMorphs then resolves each index through
`morphData+0x18`:

```text
channel index 0..53
  -> byte pair at morphData + 0x18 + channel*2
  -> first byte must match the channel
  -> second byte is the native MorphRecord index
  -> index < 176: primary table
  -> 176 <= index < 255: secondary table, index-176
  -> 255: unresolved
```

## Stack layout

| Item | Location | Capacity |
|---|---|---:|
| Weight output | `rsp+0x50` | 54 floats |
| Primary/secondary record pointer output | `rsp+0x130` | 54 pointers |
| Auxiliary pointer output | separate temporary allocation | input count |
| Frame size | `0x2E0` | — |

Do not enlarge these engine stack arrays. A merged FERF batch must use a
separate validated plan or an outer replacement that supplies its own arrays.

## Resolution loop

OG:

```asm
0x683D74  mov rax, [rsp+0x328]
0x683D7C  mov [r15], rcx          ; record pointer append
0x683D7F  add r15, 8
0x683D83  mov eax, [rax+r14]      ; source weight
0x683D8B  mov [r12-4], eax        ; weight append
0x683D90  mov rcx, [rdi+0x88]     ; auxiliary source
...
0x683DB4  add rsi, 8              ; auxiliary cursor advances every input
0x683DC5  lea rax, [rsp+0x130]
0x683DD7  je  0x683E00            ; zero resolved records -> skip evaluator
0x683DFB  call 0x682290
```

AE:

```asm
0x6E6A66  mov rax, [rsp+0x328]
0x6E6A6E  mov [r14], rcx
0x6E6A71  add r14, 8
0x6E6A75  mov eax, [rax+r15]
0x6E6A79  mov [rbp], eax
0x6E6A7C  add rbp, 4
0x6E6A80  mov rcx, [rdi+0x88]
0x6E6A9E  add r15, 4
0x6E6AA2  add r12, 8
0x6E6AC7  je   0x6E6AEE
0x6E6AE9  call 0x6E53F0
```

## Zero native records

The key negative result is confirmed on both runtimes:

- input channel weights can be nonzero;
- every channel can fail native record resolution;
- the resolved record count becomes zero;
- the Geometry Evaluator CALL is skipped entirely.

Therefore **hooking only the inner Geometry Evaluator CALL cannot implement
FERF for a custom-only head**. A design must either:

1. replace the outer ApplyMorphs batch with a validated merged batch; or
2. use an outer scoped context plus an inner injection and a proven
   zero-record fallback.

Calling original ApplyMorphs and then invoking the evaluator a second time is
rejected because the evaluator is additive and would stack deltas.

## Native-only passthrough

For unsupported layouts or any partial failure, the original ApplyMorphs must
run unchanged:

- native records stay in their original order;
- native weights stay unchanged;
- native auxiliary pointers stay unchanged;
- no FERF record is appended.

No automatic fallback after a partial geometry write.

## Record planning

FERF's runtime-independent `MorphCatalog` and `BatchPlanner` now:

- bind by resource, head part, and generation;
- reject duplicate names, null records, missing data, non-DIFF records, and
  invalid vertex counts;
- support a primary ordinal greater than 255 even though the native index path
  cannot address it;
- preserve native contributions in Additive mode;
- exclude only explicitly replaced native source channels in ReplaceMapped
  mode;
- merge duplicate record addresses into one weighted entry;
- validate the complete plan before any geometry write.

The planner is not yet connected to a runtime hook.
