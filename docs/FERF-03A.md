# FERF-03A native expression and update witness

## Baseline

The independent OG review accepts 0.2.3 installation and execution at
masks 060 and 3FF. The scoped trace retained 1024 of 315832 published
events and reported 532 unlocalized drops. Its 92 locally consistent
chains are exploratory evidence. There is no strict acceptance or live
weight readback in that capture. Original traces remain evidence for
Schema 2. The Windows installer is unchanged.

[Independent OG live review](https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/pull/3#issuecomment-7589370451)

## Bounded capture

A preallocated thread-local buffer stages up to 512 events for a complete
root invocation. The root admits descendants before calling the original,
buffers both phases and publishes contiguous rows together after return.
Publication uses a try-lock. A contention or per-root overflow loses the
entire staged scope and increments lost_scopes. Those scopes are outside
the retained set. Their numeric identities are unavailable. Individual
published scopes carry the declared row count and are validated independently.
Unknown per-event drops still invalidate completeness. Schema 2 retains
its conservative drop policy.

The 8192-row capture buffer seals when the next full scope will not fit.
Already published rows remain available. An optional dispatch geometry
token is matched within the current process only. Matching retains the
whole root and rejected roots contribute to filtered_events. In-flight
roots excluded after a full seal contribute to capacity_omitted_events
if their publication reaches the lock before Stop. Starts beyond the
deadline, or after the buffer seals, are outside admission. A save or load
that closes the current epoch excludes roots still in flight. No hot-path
allocation, log or export is used. Sequence reflects publication order
between threads and native order within each published scope.

## Synchronous argument contract

| Runtime | Batch CALL | Single CALL | Caller layout |
| --- | ---: | ---: | --- |
| OG 1.10.163 | 685E0E | 685EA2 | Batch R8=RSP+30h and R9=RSP+110h in the 1F0h caller frame. Single R8=RSP+58h and R9=RSP+60h. |
| AE 1.11.240 | 6E8CDB | 6E8D62 | Same array offsets at the direct CALL. AE Observer remains closed. |

The Batch caller appends channels below 54 to parallel stack arrays, forms
EDX from the index cursor distance divided by four, and calls synchronously.
The Single caller spills its incoming index and float to caller-owned stack
slots and sets EDX=1. RCX is MorphData and the fifth argument is dispatch
geometry. The OG setup and argument fingerprints must match before enabling
CaptureWeights. The snapshot copies only during observed admission, before
forwarding the call. It checks count, stack extent and pointer spacing,
indices below 54 and finite values. It exports an explicit status for
disabled, available, empty input, invalid count/stack/index, nonfinite or
filter-excluded snapshots. Only copied values reach export.

Batch snapshots represent filtered inputs. Missing channels are unknown.
The Analyzer reports explicit zero inputs and token-local transitions
separately from disappearances. Single samples are local updates. Count zero
is input evidence only. Resolved native record count, resource generation
and topology remain unverified in game. A strict witness matches the
resolver, reset, commit return and subsequent HeadBatch/BatchDispatch on
one thread and one part with matching shape and geometry tokens. It does
not establish numerical vertex reset.

## Isolated OG experiment

1. Install the new package only in the existing isolated OG profile.
   Disable competing hooks including TRIEMF. With the process closed,
   copy experiment-configs/FERF.Weights.ini to F4SE/Plugins/FERF/FERF.ini.
2. Start the existing OG F4SE entry and load the disposable test save.
   The new INI enables mask 3FF and arms on PostSaveGame. When ready to
   observe, save into a disposable slot and immediately perform the target
   action. The next short window defaults to 500 ms. Repeat with idle,
   blink, vanilla dialogue and available custom/multiple HeadParts.
3. Save again or begin loading the test save to stop and export the prior
   window. Saving also arms the next window. The matching FERF-Trace-{GUID}
   CSV and JSON and FERF.log are under Documents/My Games/Fallout4/F4SE.
4. Run the packaged analyzer beside native_channels.json.

       python trace_analyzer.py "FERF-Trace-{GUID}.csv" --manifest "FERF-Trace-{GUID}.json" --json trace-summary.json

5. Check mask 3FF and the build commit, strictWitnesses and qualified
   samples. Capture a changing JawOpen and any actually present smile or
   lid channels. The observed and unobserved name lists are evidence for the
   particular window. If filtering helps, set CaptureGeometry to a token
   from this process. The duration and filter are reread at each trigger.
   Hook and weight switches require a restart. Rediscover or omit the
   filter after rebuilding a model or restarting. Use additional short windows when
   the chosen action falls outside the window. Record failures and clean
   exit. Restore the default INI with the process closed.

## Offline retargeting preparation

The synthetic playback maps JawOpen to FERF_Test_Mouth_Open using an
explicit absolute sequence 0.75, 0.25, 0 and a bound resource-local primary
DIFF record. Tests preserve native records and ordering, accept custom-only
planning with no native records, and remove the proxy contribution at
explicit neutral. Omitted live inputs cannot stand in for explicit neutral.
Resource lifetime, generation, topology and the numerical restoration
contract still gate any evaluator integration. L3/L4 and production writes
remain disabled. G5-L2 stays PARTIAL until a new live capture qualifies.
