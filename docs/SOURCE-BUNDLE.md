# Experimental candidate and corresponding source

`tools/distribution/stage_candidate.py` prepares a candidate ZIP from the
successfully built DLL and actual clean dependency checkouts used in that
build. It checks exact FERF and pinned upstream revisions, archive CRCs,
spdlog v1.16.0 source archive SHA-256, the actual xmake recipe declaration,
required license files, DLL PE/embedded commit and default-off configuration.
The configured target/link/package inventory is validated against the five
expected targets, sole linked spdlog package, version and configuration.
This is a configured-inventory check, not an independent binary linker map.

The Windows plugin workflow uploads the ZIP only after compile/link and
these package checks pass. A failed inventory or source check must prevent
upload. The package is an experimental read-only candidate, not a release
or a live acceptance claim. For direct reproduction:

```powershell
./tools/build/compile-upstream.ps1 -StageCandidate
```

Source archives preserve tracked content included by git archive and the
individual licenses. Extract FERF.zip as the FERF project, commonlibf4.zip as
the dependency root, commonlib-shared.zip into its lib/commonlib-shared and
dearmoddingui-api.zip into its lib/dearmoddingui-api. The recipe and spdlog
archives preserve the build recipe and dependency source. For the standard
Git-based build, clone the repositories at the exact source-manifest
revisions with recursive submodules and run tools/build/compile-upstream.ps1.

The staged ZIP contains no Shinano TRI/NIF, game binaries, saves, MO2 files,
or third-party reference archives. Existing local test overlay remains
separate. The bundled default INI is disabled; the explicit Shinano Shadow
INI is only for the owner's isolated OG profile with the existing overlay.
No proxy mutation or production deployment is authorized.
