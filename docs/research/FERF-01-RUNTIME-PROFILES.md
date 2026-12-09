# FERF-01 — Runtime Profiles

## Supported profiles

| Profile | Version resource | ApplyMorphs | Batch CALL | Single CALL |
|---|---|---:|---:|---:|
| OG | `1.10.163.0` | `0x683C90` | `0x685E0E` | `0x685EA2` |
| AE | `1.11.240.0` | `0x6E6980` | `0x6E8CDB` | `0x6E8D62` |

Both ApplyMorphs prologues are:

```text
48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57
```

The identical prologue does not make the addresses portable. Each profile
carries its own RVAs, CALL displacements, and evaluator/accessor addresses.

## Fail-closed rules

- Unknown runtime: log, install no hooks, make no engine calls.
- Known runtime but prologue mismatch: log, install no hooks.
- Known runtime but either CALL target mismatch: log, install no hooks.
- Hook patch failure: restore both CALL sites and report the failure.
- No RVA arithmetic from another version. No "close enough" version match.

## Unsupported versions

1.10.980, 1.10.984, 1.11.137, 1.11.169, 1.11.221, and all other NG/AE
intermediates are outside the FERF-01 matrix. Historical research may mention
them; they must not receive production hooks.
