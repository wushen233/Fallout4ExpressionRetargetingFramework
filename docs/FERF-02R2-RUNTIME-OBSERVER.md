# FERF-02R2 Runtime Observer

## Sites

| Site | OG CALL | AE CALL | Forwarded ABI |
|---|---:|---:|---|
| ResetCall1 | `0x685B56` | `0x6E87F4` | manager, shape |
| ResetCall2 | `0x685BC8` | `0x6E886A` | manager, shape |
| NormalCommit | `0x678F68` | `0x6DE47E` | geometry, base, `R8B` flag |
| FeatureCommit | `0x678F25` | `0x6DE456` | geometry, base, auxiliary pointer, `R9B` flag |
| HeadBatch | `0x685C0F` | `0x6E88B1` | node, caller batch context |
| BatchDispatch | `0x685E0E` | `0x6E8CDB` | morph data, count, indices, weights, geometry |
| SingleDispatch | `0x685EA2` | `0x6E8D62` | one-element equivalent |

Normal and feature commit use separate function-pointer types. The feature
detour forwards the complete auxiliary pointer and the original fourth byte.
Every detour calls the original function before returning. Return registers are
ignored by the observed callers.

## Capture

`EnableDispatcherHook=1` requests BatchDispatch and SingleDispatch.
`EnableResetObserver=1` requests ResetCall1/2, NormalCommit, FeatureCommit and
HeadBatch. `EnableCapture=1` enables the bounded capture window.

The default `config/FERF.ini` keeps all observer and capture switches at zero.
Do not enable them until the live installation gate is cleared.

Each event stores a call-site identity, enter/exit state, thread ID, scope,
parent scope, nesting, and opaque argument tokens. Host pointers are never
followed during export. Resource generation, buffer identity, and any unknown
identity are exported as `UNKNOWN`.

The optional `CaptureWeights=1` copies at most 54 native indices and weights at
the dispatcher boundary. It is disabled by default because the caller-owned
array lifetime has not been established for a live capture.

## Control

When capture is enabled, `kPostLoadGame` starts the window. `kPreSaveGame` and
`kPreLoadGame` stop the window and export the trace. A save after the test
sequence therefore produces the CSV and manifest without requiring another
load.
