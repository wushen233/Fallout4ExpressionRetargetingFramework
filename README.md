# Fallout 4 Expression Retargeting Framework (FERF)

A native F4SE framework for real-time facial expression retargeting, custom morph
mapping, and extended FaceGen animation evaluation in Fallout 4.

## Status

`FERF-01` — foundation and dual-runtime research. This repository is not a
functional expression retargeting plugin yet. Do not deploy it as a gameplay
feature.

## Supported runtimes

FERF targets exactly two Fallout 4 runtimes:

- Fallout 4 1.10.163 (`1.10.163.0`)
- Fallout 4 1.11.240 (`1.11.240.0`)

Every other runtime must fail closed: no hooks are installed, no unverified
engine calls are made, and no runtime-specific address is reused across
versions.

## FERF-01 scope

- Independent project and CI foundation.
- Audit of the ARDEP Expression Core, TRIEyeMovementFramework, and
  HeadMorphLimit reference projects.
- Independent OG / AE binary identity, native FaceGen pipeline, dispatcher, and
  morph-record research.
- Canonical 54-channel catalog and runtime-independent retargeting core.
- Offline native-engine validation harness.
- Read-only, fail-closed diagnostic F4SE plugin.

FERF-01 does not modify native expression arrays, TESNPC morph sliders, FOD
vertices, or dynamic triangle vertices, and does not call an unverified geometry
evaluator.

## Documents

- `docs/FERF-STATUS.md` — current branch, evidence, blockers
- `docs/FERF-ARCHITECTURE.md` — layering and safety boundaries
- `docs/FERF-ROADMAP.md` — FERF-01 through FERF-08
- `docs/FERF-01-ACCEPTANCE.md` — criterion-by-criterion status
- `docs/research/` — independent binary, pipeline, ABI, and reference audits

## Layout

```text
src/core/        Runtime-independent catalog and retargeting logic
src/plugin/      F4SE plugin entry point and fail-closed runtime gate
src/runtime/     OG and AE runtime profiles and ABI declarations
src/diagnostics/ Bounded, default-off diagnostic instrumentation
tools/research/  Reproducible PE and native-table extraction
tools/offline_engine/ Unicorn / NumPy native-engine oracle
tests/           C++ and Python tests
docs/            Architecture, status, and evidence documents
research-local/  Ignored local reference material and game binaries
```

## Build

Requires Windows x64, MSVC, and xmake 3.x.

```powershell
xmake f -y -m release
xmake build -y ferf_core
xmake run ferf_tests
```

The F4SE plugin target is built only in a local FO4 workspace that provides the
locked CommonLibF4 profile:

```powershell
xmake f -y -m releasedbg --ferf_build_plugin=y
xmake build -y FERF
```

The diagnostic dispatcher hook is disabled by default. Its only configuration
file is `Data/F4SE/Plugins/FERF/FERF.ini`; enabling it without an isolated test
profile is not supported.

## Research integrity

Game executables, original game assets, third-party source archives, and local
captures are not committed. Reference projects stay in their own repositories
and are not redistributed. `research-local/` is ignored.

## License

No license has been declared yet. The reference and third-party license audit is
incomplete. Nothing in this repository grants redistribution rights to
reference-project code or game assets. Do not redistribute until the audit and
an explicit license decision are complete.
