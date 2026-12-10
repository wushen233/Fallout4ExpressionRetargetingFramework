# Staged candidate and corresponding source

`tools/distribution/stage_candidate.py` prepares a candidate ZIP from an
already-built DLL and the actual clean dependency checkouts used in that build.
It checks exact FERF and pinned upstream revisions, archive CRCs, spdlog
v1.16.0 source archive SHA-256, the actual xmake recipe declaration, required
license files, the DLL's PE and embedded commit, and default-off configuration.
It excludes untracked/ignored local game resources by using Git archives.

It is not yet a public Artifact workflow. Before distribution, compare
the build's resolved target/package/link inventory with the source manifest.
The staged manifests deliberately mark publication and live acceptance false.

Example (after a successful build; actual paths required):

```powershell
python tools/distribution/stage_candidate.py `
  --dependency-root $commonlibRoot `
  --recipe-root $actualXmakeRepo `
  --spdlog-archive $actualSpdlogSourceZip `
  --dll data/F4SE/Plugins/FERF.dll `
  --output build/FERF-staged-candidate.zip
```

Source archives preserve all tracked content included by git archive and the
individual licenses. Extract FERF.zip as the FERF project, commonlibf4.zip as
the dependency root, commonlib-shared.zip into its lib/commonlib-shared and
dearmoddingui-api.zip into its lib/dearmoddingui-api. The recipe and spdlog
archives preserve the build recipe and dependency source. For the standard
Git-based build, clone the repositories at the exact source-manifest
revisions with recursive submodules and run tools/build/compile-upstream.ps1.

The staged ZIP contains no Shinano TRI/NIF, game binaries, saves, MO2 files,
or third-party reference archives. Existing local test overlay remains
separate. No proxy mutation or production deployment is authorized.
