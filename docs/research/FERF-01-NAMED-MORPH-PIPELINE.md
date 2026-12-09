# FERF-01 — Named Morph Pipeline

## Signature

```cpp
using NamedApply = bool (*)(
    void* morphData,
    const RE::BSFixedString& name,
    RE::BSTriShape* geometry,
    float weight,
    bool fodMode);
```

Observed register use: `RCX = morphData`, `RDX = name`, `R8 = geometry`,
`XMM3 = weight`, fifth argument on the stack. The return is `bool`.

## Control flow

```text
NamedApply
  ├─ construct temporary BSFixedString from name
  ├─ NamedLookup / inlined lookup
  │    ├─ primary accessor for index 0..175
  │    ├─ secondary accessor for index 176..254
  │    └─ no record for 255
  ├─ if record not found: return false
  ├─ if fodMode != 0: FOD Evaluator(count=1, record, weight, geometry)
  └─ else:            Geometry Evaluator(count=1, record, null, weight, geometry)
```

OG evidence:

- `0x683C1B` call to `0x684010` (NamedLookup);
- `0x683C34` compares the fifth-argument byte;
- `0x683C46` FOD branch;
- `0x683C5A` geometry branch;
- `0x683C84` return with `bool`.

AE evidence:

- inlined lookup `0x6E6890–0x6E6913`;
- `0x6E691D` compares the mode byte;
- `0x6E693C` FOD branch;
- `0x6E6953` geometry branch;
- `0x6E6970` return.

## Design consequence

HeadMorphLimit's OG hook sits on the NamedLookup call at `0x683C1B`. AE has no
equivalent call from NamedApply because the loop is inlined. A hook on AE
`0x6E6DB0` would not cover all NamedApply traffic.

## Backend B assessment

NamedApply is a viable research path for CharGen-style named morph application,
but FERF-01 has not proven:

- its behaviour under per-frame animation weights;
- whether the FOD branch mutates persistent FOD data;
- whether it is safe to call from the animation thread;
- whether it triggers render submission or requires a head rebuild.

Therefore Backend B is **CONDITIONAL**, not the first production choice.
