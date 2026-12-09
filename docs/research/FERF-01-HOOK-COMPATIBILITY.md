# FERF-01 — Hook Compatibility Inventory

## Existing consumers

| Project | Runtime | Hook site | Target | Notes |
|---|---|---:|---|---|
| TRIEMF | OG | `0x685E0E` | ApplyMorphs `0x683C90` | Batch dispatcher CALL |
| TRIEMF | OG | `0x685EA2` | ApplyMorphs `0x683C90` | Single dispatcher CALL |
| HeadMorphLimit | OG | `0x683C1B` | NamedLookup `0x684010` | Name registration/lookup path |
| FERF diagnostic | OG | `0x685E0E`, `0x685EA2` | ApplyMorphs | Disabled by default |
| FERF diagnostic | AE | `0x6E8CDB`, `0x6E8D62` | ApplyMorphs | Disabled by default |

## Conflict analysis

- TRIEMF and FERF would occupy the same two OG CALL sites.
- Installing two independent detours on one CALL site is not compatible.
- The correct long-term answer is a shared FaceGen dispatch bridge with ordered
  consumers, not deleting the original target check or stacking patches.
- HeadMorphLimit's OG site is different, but its name lookup and FERF's record
  resolution both touch the same morph data; ownership must be coordinated.
- AE `NamedApply` inlines the lookup, so an AE HeadMorphLimit hook cannot be
  ported by replacing `0x683C1B` with `0x6E6DB0`.

## FERF-01 rule

FERF's diagnostic hook is read-only, default-off, and verified against exact
bytes. A runtime test that loads TRIEMF must not enable the FERF hook. The first
runtime acceptance must use an isolated profile without competing hook owners.
