# FERF-03B-R1 qualification gate localization

At 0.2.5, the ordinary OG image gate passed and the qualification gate
refused to install. The shared error did not distinguish effective
configuration from a changed or unreadable memory region.

The local OG reference image SHA-256 is
de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1.
Independent raw PE checks matched all four published fingerprints and
found no overlapping base relocation.

| Region | RVA | Extent | FNV-1a |
| --- | ---: | ---: | --- |
| FeatureCommit | 1BC3650 | 1B7 | FD480E3698EF9824 |
| PackedPositionWriter | 1BC40C0 | 2F9 | 2DB3E70B582F8B40 |
| ApplyMorphs | 683C90 | 170 | 56E106C9130835A7 |
| GeometryEvaluator | 682290 | 38 | 483026B38F329DCF |

0.2.6 logs the requested INI path, its process-opened backing path when
available and the values returned by profile reads. It reports missing
settings separately. It runs all four region checks, including when a
qualification setting is missing, and refuses to install on any failure.

For a readable mismatch it compares the loaded bytes with the mapped disk
executable only if that disk region independently matches the existing
fingerprint. A maximum of 12 bytes of context is logged. E8, E9 and FF25
patterns are reported as branch candidates. Instruction boundaries and
ownership require independent evidence. The disk comparison supplies
diagnostics only and cannot authorize installation.

## One startup

With the isolated OG process closed, replace only FERF.dll in the existing
FERF qualification overlay with the packaged 0.2.6 file. Keep the current
INI and other mods as configured. Start the same F4SE entry once. At the
menu, retain FERF.log from Documents/My Games/Fallout4/F4SE. No save load or
capture is needed. The log should include the effective INI and four
QualificationRegion lines. Return the full block through either
qualification refused or observer install status. The new qualification
remains pending until those process readings are available.
