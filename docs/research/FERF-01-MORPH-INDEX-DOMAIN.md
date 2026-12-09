# FERF-01 — Morph Index Domain and 176/255 Boundaries

## Four separate domains

| Domain | Size | Meaning |
|---|---:|---|
| Native animation channels | 54 | Expression names consumed by the batch wrapper |
| CharGen DIFF name registration | 176 | Names admitted by the native registration path |
| Native index lookup | 255 | Primary/secondary accessor branch boundary |
| TRI resource records | per resource | Actual MorphRecord count and geometry vertex count |

FERF's own morph registry is not limited by 176 or 255. Those numbers belong to
the native CharGen name/index path, not to an FERF resource-local registry.

## Native lookup

Both `NamedLookup` implementations and the inline AE lookup use the same
structure:

```text
index = byte_table[i]
if index < 176:        primaryAccessor(tables, index)
else if index < 255:   secondaryAccessor(tables, index - 176)
else:                  no record
```

Evidence:

- OG `0x68405F`–`0x68408D`: `cmp 0xB0`, `cmp 0xFF`, `add 0xFFFFFF50`.
- AE `0x6E68AC`–`0x6E68DE`: same sequence.
- ApplyMorphs `0x683D27` / `0x6E6A20`: same sequence for animation dispatch.

## Accessor formulas

Primary:

```c
record = tables->primary[index];
record_address = tables[0] + index * 0x38;
```

Secondary:

```c
record = tables->secondary[index - 176];
record_address = tables[0x18] + (index - 176) * 0x30;
```

The secondary stride is **0x30**, not 0x38. The primary stride is 0x38. This is
a material correction to any single-record-layout assumption.

## Table layout

Observed in both accessors:

| Offset | Meaning |
|---:|---|
| `0x00` | Primary record array pointer |
| `0x10` | Primary count |
| `0x18` | Secondary record array pointer |
| `0x28` | Secondary count |

The lookup loop checks the count before calling an accessor. The accessor itself
does **not** return null when the count is zero: it takes a base-zero path and
returns `index * stride` as an address. That is a small non-null pointer, not a
valid record. Direct callers must check the count themselves.

## Registration cap

OG `0x683484` and AE `0x6E6134`–`0x6E6141` clamp the input count to `0xB0`:

```asm
mov ebp, [r13+0x10]
mov eax, 0xB0
cmp ebp, eax
cmova ebp, eax
```

This is a name-registration cap. It is not a licence to patch the immediate to
0xFF or to enlarge a fixed array.

## Historical examples

HeadMorphLimit's Chocolat measurements are **HISTORICAL**: the same name can
have different local indices and vertex counts in the main face and the outline
mesh. FERF must resolve by resource-local record identity, never by a global
name-to-index map.
