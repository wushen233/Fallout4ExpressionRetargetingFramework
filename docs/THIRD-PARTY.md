# Third-Party and Reference Boundary

FERF has **no declared license yet**. The reference and third-party audit is not
complete, and no license text in this repository should be read as granting
rights to reference-project code or game assets.

## Reference projects

| Project | Distribution status | FERF use |
|---|---|---|
| ARDEP Expression Core | GPL-3.0-or-later with Modding and Linking Exceptions. Not redistributed. | Reference audit only; no source copied into FERF. |
| TRIEyeMovementFramework | Workspace-owned reference with no license file; default copyright applies. Archive hash recorded. Not redistributed. | Reference audit only; no production source copied. |
| HeadMorphLimit 0.3.0 | Owner-provided research package. No standalone redistribution license identified. Not redistributed. | Reference audit; independent synthetic reproduction scripts remain in ignored `research-local/`. |
| HeadMorphExtensionPOC | Workspace-owned; no license file. Not redistributed. | Read-only legacy geometry/FaceGen reference. |
| LooksMenuFaceMorphLab | F4EE-derived; upstream license unknown and not present. Not redistributed. | Read-only legacy morph/UI reference. |

## External dependencies

CommonLibF4 and the F4SE SDK are not vendored in this repository. Local builds
use the Owner's locked workspace profiles. A separate Windows compile-only CI
job now obtains the upstream CommonLibF4 source at a pinned revision and
initializes its recursive submodules; no source is vendored in FERF. See
`tools/build/compile-upstream.ps1` for exact revisions.

Upstream CommonLibF4 declares GPL-3.0-or-later with a Modding Exception and
a GPL-3.0 Linking Exception (with Corresponding Source). FERF has not yet
declared a license. Do not publish the linked DLL as a public CI artifact
or release until the owner makes an explicit license decision and the
corresponding-source and third-party requirements are addressed. The compile
job does not download any game binary or model asset.

## Game material

The repository does not contain:

- `Fallout4.exe` or any Bethesda binary;
- NIF, TRI, BA2, BSA, DDS, or other game assets;
- Address Library data;
- MO2 profiles, saves, or user configuration;
- reference source archives or release DLLs.

`research-local/` is git-ignored and is the only local location for reference
archives, game images, captures, and reproduction outputs.

## Original code

The `ferf_core`, `ferf_tests`, `FERF` plugin shell, research tools, and
documentation in this repository are original FERF work unless a file says
otherwise. No third-party implementation has been copied into them.
