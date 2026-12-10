# Fallout 4 Expression Retargeting Framework (FERF)

A native F4SE framework for real-time facial expression retargeting, custom morph
mapping, and extended FaceGen animation evaluation in Fallout 4.

## Status

`FERF-02` — native reset contract and record-batch POC. This repository is not
a functional expression retargeting plugin yet. Do not deploy it as a gameplay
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

## FERF-02 scope

- Independently verify the OG/AE dynamic-vertex reset chain.
- Execute the real reset helper, commit helpers, DIFF evaluator, and native
  ApplyMorphs resolution in the Unicorn oracle.
- Add a resource-local MorphCatalog and BatchPlanner.
- Extend the default-off diagnostic with reset/commit/batch observation.

FERF-02 does not install a write-capable production hook or claim in-game
success.

## Documents

- `docs/FERF-STATUS.md` — current branch, evidence, blockers
- `docs/FERF-ARCHITECTURE.md` — layering and safety boundaries
- `docs/FERF-ROADMAP.md` — FERF-01 through FERF-08
- `docs/FERF-01-ACCEPTANCE.md` — criterion-by-criterion status
- `docs/FERF-02-ACCEPTANCE.md` — WIP gate status
- `docs/FERF-02R2-HOOK-INSTALLATION.md` — Win32 transaction installer
- `docs/FERF-02R2-RUNTIME-OBSERVER.md` — observer ABI and capture controls
- `docs/FERF-02R2-TRACE-PROTOCOL.md` — CSV and analyzer contract
- `docs/FERF-02R2-G5-TEST.md` — isolated G5 test procedure
- `docs/research/` — independent binary, pipeline, ABI, and reference audits

## Layout

```text
src/core/        Runtime-independent catalog and retargeting logic
src/plugin/      F4SE entry point, fail-closed runtime gate, diagnostics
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

The F4SE plugin can be built in a local FO4 workspace that provides the
locked CommonLibF4 profile:

```powershell
xmake f -y -m releasedbg --ferf_build_plugin=y
xmake build -y FERF
```

A separate Windows compile-only CI job uses the pinned Dear-Modding-FO4
upstream checkout (including recursive submodules). To reproduce that
configuration in a clean checkout using PowerShell 7:

```powershell
./tools/build/compile-upstream.ps1
```

This path uses `FERF_COMMONLIBF4_ROOT` rather than the local workspace
resolver. It does not replace the owner's local dependency profile or establish
runtime compatibility. Linked DLL distribution requires the corresponding source and dependency
notices described in [docs/DISTRIBUTION.md](docs/DISTRIBUTION.md).

The diagnostic dispatcher hook is disabled by default. Its only configuration
file is `Data/F4SE/Plugins/FERF/FERF.ini`; enabling it without an isolated test
profile is not supported.

The plugin declares no Address Library dependency and lists both supported
runtimes in its F4SE version metadata.

## Research integrity

Game executables, original game assets, third-party source archives, and local
captures are not committed. Reference projects stay in their own repositories
and are not redistributed. `research-local/` is ignored.

## License

Original FERF code is licensed under the [GNU General Public License,
version 3 or later](LICENSE), with the additional permissions in
[EXCEPTIONS](EXCEPTIONS). See [COPYRIGHT.md](COPYRIGHT.md) for scope.

For those exceptions, the Modded Code is Fallout 4 (and its variants);
the Modding Libraries include F4SE. This declaration does not license
third-party reference projects, game assets, test head models, or local
captures. Distribution of linked binaries requires corresponding source
and notices for the actual dependencies; see [docs/DISTRIBUTION.md](docs/DISTRIBUTION.md).
