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
- Hook patch failure: attempt to restore both CALL sites and report the exact
  failure. If a restore itself fails, report that unrecoverable state instead
  of claiming a clean rollback.
- No RVA arithmetic from another version. No "close enough" version match.

## Loader metadata

The plugin uses a local CommonLibF4 plugin template that:

- declares `UsesAddressLibrary(false)` and `UsesAddressLibraryNG(false)`;
- lists both `F4SE::RUNTIME_1_10_163` and `F4SE::RUNTIME_1_11_240` as
  compatible versions;
- marks the plugin layout-dependent, because its RVAs are exact-version data.

This prevents F4SE from demanding an Address Library `.bin` that FERF does not
use, and prevents the metadata from claiming AE-only compatibility.

## Installation timing

The diagnostic hook is installed during F4SE plugin load, before the render
loop. The installer re-reads each CALL target immediately before writing, but
does not suspend game threads. That residual race is acceptable only for the
default-off diagnostic and is not a production hook claim.

## Unsupported versions

1.10.980, 1.10.984, 1.11.137, 1.11.169, 1.11.221, and all other NG/AE
intermediates are outside the FERF-01 matrix. Historical research may mention
them; they must not receive production hooks.
