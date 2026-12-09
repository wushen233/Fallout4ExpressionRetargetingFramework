# FERF-01 — Head Morph Data Binding

Evidence level: **VERIFIED_STATIC** for offsets, **UNKNOWN** for ownership and
lifetime details.

## Observed head morph data

The `morphData` argument used by ApplyMorphs, NamedApply, and the accessors
contains:

| Offset | Meaning | Evidence |
|---:|---|---|
| `0x10` | Morph table pointer | Accessors load `[rcx+0x10]` |
| `0x18` | 54 × 2 byte channel/index map | ApplyMorphs loop |
| `0x90` | Index-table storage selector | Named lookup |
| `0x98` | Index byte table pointer | Named lookup |
| `0xA0` | Record count | Named lookup loop bound |

The table object at `morphData+0x10` contains the primary and secondary arrays
and counts described in `FERF-01-MORPH-INDEX-DOMAIN.md`.

## Binding rules

- The identity is resource-local: a MorphRecord belongs to the geometry or TRI
  resource that owns its table.
- A name must be resolved to a record in the current resource before a weight is
  submitted.
- A global `name -> index` map is invalid.
- Raw record pointers must not outlive the resource generation that produced
  them.

## Unknowns

- exact construction and destruction of the table object;
- reference-count ownership of the compressed data pointer;
- whether the 54 × 2 map can be rebuilt without a head regeneration;
- whether the same table is shared across head parts;
- safe read boundaries under concurrent rebuild.

These are FERF-02/06 blockers, not assumptions to encode in production.
