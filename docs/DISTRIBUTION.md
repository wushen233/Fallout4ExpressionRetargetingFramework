# Experimental binary distribution

FERF original code: GPL-3.0-or-later with the additional permissions in
../EXCEPTIONS. The license decision does not waive dependency obligations.

The compile-only workflow uses the exact upstream revisions recorded in
`tools/build/compile-upstream.ps1`. It must first complete compilation,
linking and DLL identity checks before any experimental package is accepted.

## Required contents for a downloadable experimental artifact

- The exact FERF.dll and default-off FERF.ini, analyzer, build identity and
  explicit experimental instructions.
- FERF LICENSE, EXCEPTIONS and copyright notice.
- Corresponding source for the exact FERF build, including the build scripts
  and templates, and the source and notices of linked dependencies as
  required by their licenses. Preserve their respective licenses; do not
  relicense external source as FERF. Supply the corresponding source
  alongside the binary, not merely an unpinned repository homepage.
- Exact build and dependency identities, including CommonLibF4,
  commonlib-shared, DearModdingUI-API and the actual resolved spdlog
  source/version/configuration. The standalone profile uses a clean configuration and the pinned upstream's
  default-off five optional commonlib packages.

## Current boundary

The first standalone compile attempt failed before compilation: calling
Trim() on the empty PowerShell output of git status. The build script now
uses an array count for the clean-worktree check. Successful Windows
compile/link and actual package/source verification are still required.

The experimental Artifact upload is gated by successful compilation and the
source-bundle/configured-inventory checks in docs/SOURCE-BUNDLE.md. Do not publish Bethesda binaries,
Shinano TRI/NIF, other third-party game assets, saves, or MO2 profiles.
These remain local to the owner. A verified remote build is not a live
game test, and does not authorize proxy writes.

The second standalone run reached configuration after validating all three
pinned Git revisions, but xmake rejected the optional CommonLib arguments
before registering the conditional subproject. The explicit standalone root
now opts in at initial parsing; use a clean configuration and upstream defaults.

The third standalone build (47fc3f3a, run 48627601867) completed successfully.
The actual target inventory resolved spdlog v1.16.0 (compiled library, std::format,
wide-character support), with no optional CommonLib package enabled. The DLL
was AMD64 PE32+, 6,066,176 bytes, embedded source identity verified. The next
workflow builds and validates the downloadable package from its own commit;
the previous compile-only runner did not upload a DLL.
