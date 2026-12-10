# FERF-02 — Dual-Runtime Offline Oracle

Status: **VERIFIED_OFFLINE** for the cases below. No game process was launched.

## Images

| Image | SHA-256 | Result |
|---|---|---|
| OG | `de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1` | executed |
| AE installed | `fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8` | executed |
| AE local FERF-01 copy | `061c1ab3738612dbc46d748f02c27795a1003501c90c15d1e649d8a07fcbbb4e` | executed |

All three images passed the same reset/commit/evaluator cases. The installed AE
copy is the owner's runtime image and is stored under ignored
`research-local/binaries/ae/Fallout4.exe`.

## Harness

The Unicorn fixture executes the real image code for:

- reset helper;
- normal commit helper;
- Geometry Evaluator;
- DIFF evaluator;
- dynamic-to-temp conversion;
- native ApplyMorphs record resolution;
- primary/secondary accessors.

Allocator, lock, temporary-holder lifetime, and thread-id helpers are stubs.
The reset commit, DIFF math, dynamic copy, and native record resolution are
executed, not stubbed.

The fixture also uses guard bands around the dynamic buffer, base buffer,
records, and auxiliary allocation.

## Results

| Case | OG | AE installed | AE local copy |
|---|---|---|---|
| reset commits nonzero base into dynamic vertices | PASS | PASS | PASS |
| no-reset evaluator calls accumulate (`1 + 1 = 2`) | PASS | PASS | PASS |
| reset after accumulation returns to base | PASS | PASS | PASS |
| reset helper null-interface early return leaves dynamic unchanged | PASS | PASS | PASS |
| weights 0, 0.375, 0.5, 0.75, 1.0 after reset | PASS | PASS | PASS |
| native resolved record applies once | PASS | PASS | PASS |
| zero resolved native records skips evaluator | PASS | PASS | PASS |
| auxiliary entries preserve original-channel selection | PASS | PASS | PASS |
| primary high record ordinal 254 applies | PASS | PASS | PASS |

Total result cases: **27/27 PASS** across the three images (9 cases per image).
The weight sweep contains five sub-cases per image; all passed.

Representative values:

```text
nonzero base: (0.5, 0.25, 0.125)
no reset, two weight-1 calls: x = 2.0
reset after that: back to x = 0.5
weight 1 after reset: x = 1.5
weight 0 after reset: x = 0.5
native record after reset: x = 1.5
zero native records: no evaluator call; x remains 0.5
primary high index 254: x = 3.5
```

The auxiliary test used input channels 0 and 2 with source pointers
`aux0`, `aux1`, `aux2`; the evaluator received `[aux0, aux2]` with count 2.
This confirms that native input-to-record auxiliary selection is preserved for
the tested resolved-channel case. It does not prove behavior for every mixed
null/unresolved channel combination; that remains **UNKNOWN**.

## Evidence boundary

VERIFIED_OFFLINE:

- reset helper commits an external base pointer to the dynamic buffer;
- reset is required before an absolute-weight evaluation;
- repeated evaluator calls without reset accumulate;
- a reset returns the dynamic buffer to the nonzero base;
- zero native records skip the inner evaluator;
- native ApplyMorphs resolves and applies one native DIFF record;
- primary high ordinal 254 and the tested auxiliary mapping work.

UNKNOWN:

- feature-commit path in the live reset cycle;
- STAT/secondary full batch behavior;
- malformed/unresolved auxiliary combination in a live resource;
- real game scheduling, locks, ownership, and render submission;
- any 1.11.240 runtime behavior not exercised by the local images.

## Reproduction

The harness is local-only because it loads game executables:

```powershell
python research-local\repro\run_ferf02_oracle.py
```

Output:

```text
research-local/repro/out/ferf02-oracle.json
research-local/repro/out/ferf02-oracle.stdout.txt
```

The public repository contains the result summary and the RVAs; it does not
contain the game executables.
