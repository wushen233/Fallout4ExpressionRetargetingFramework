# FERF-03C-R11 0.3.13

R10 accepted only the persistent core at 25% (6543 verified, 6516 outside
capture, no controlled or proxy shadow failures, sticky disabled=false).
6546 inclusive samples totaled 6823639100 ns, max 2482200 ns. Recovery,
reactivation, GPU appearance and exclusive cost still need live evidence.

## Profile and arithmetic

ExpressionProfile binds engine-independent string IDs in first-use order.
Use up to 64 targets, 3456 edges, source IDs 0..53, finite gains and
present weights in [0,1]. Sum linear edge products in declaration order
(binary64), apply global gain, saturate to [0,1], round to float once.
Absent sources are ignored. Present and positive bitsets identify zero.
Invalid plans must be discarded. Plans are local to one live cache.
The production path reads retained groups from raw TRI, including the
tail. Reference replays independently compacted OG runs. Both begin with
fresh native XYZ and round scale*weight, component product and addition
separately. Never publish partial output after failure.

## Isolated OG measurements

Start from config/FERF.Shinano-Shadow.ini. Restart per mode, load the same
test save and repeat the same animation and camera interval. Capture a
manifest after warmup and again after measurement. Difference totals and
counts. Keep capture durations equal. No new hooks. Legacy preserves
capture-only pilots and persistent behavior. MeasurementMode values:

- NativeBaseline measures target wall time with executor work skipped after lookup.
- Shadow enables continuous single-target read-only validation.
- SingleProxy requires the four R10 opt-ins and original pinned TRI.
  Check persistentCommitArmed before interpreting this run.
- MultiProxy runs only owned shadow arithmetic. Leave all write flags zero.
  With existing pinned TRI, use this many-to-one transport probe:

```ini
[Retarget]
MeasurementMode=MultiProxy
EnableBatchCommitExperiment=0
BatchGain=0.25
BatchEdgeCount=2
BatchEdge0=41,FERF_Test_Mouth_Open,1
BatchEdge1=0,FERF_Test_Mouth_Open,0.5
```

For true overlap use an owner-local Shinano Head.tri with identical neutral
and ordered topology, existing FERF_Test_Mouth_Open and another independently
named FERF_ primary DIFF with nonzero overlapping vertices. Update the
read-only ProxyTriSha256 and replace the second edge target. Keep the
original ProxyRecordName as the native observation anchor. Never distribute
the TRI. No runtime write path for batches, including when the reserved
switch is set. Each owned record is bound to the same hashed TRI. Every
mapped record requires unique primary name, address, scale, payload and
layout checks at entry, locked decode, commit and exit. Set changes reset
stability. Native lifetime leases, same-address ABA and live qualification
of multi-record lock observations remain open.

batchExact counts qualified float and pack comparisons against the scalar
reference with verified native output. batchFallback counts qualified native
zero plans. batchRejected includes warmup and incomplete active dispatches.
These are shadow counters. Exercise positive, explicit zero, positive and
omission separately with a nonempty native prefix. R10 recovery requires
actual decoded native replay, exact XYZ, post-commit packed bytes, same
thread, resource, epoch and binding. Require a fresh ready observation
before reactivation. Interrupted writes require process restart.

timingNs contains count, total, max and histogram (<1, 2, 4, 8, 16, 32,
64 microseconds then overflow). Eligibility times target confirmation,
validation covers dispatch binding and topology, basis covers decode and
comparison, oracle covers native reconstruction, owned includes scalar
verification for batches. Commit times the forwarded native call. Inclusive
includes engine time. Do not sum partial stages as exclusive cost. Compare
against baseline, targeting <=250 us incremental mean. Verify GPU separately.

## Reproduction

Windows Release CI builds ferf_tests and ferf_benchmark with xmake 3.1.1.
Run xmake run ferf_benchmark after building the target. Each row uses 4096
vertices, 1/8 retained groups, 512 iterations after warmup. Only evaluation
and production composition are timed. new_calls tracks ordinary scalar C++
operator new on the benchmark thread. Runtime allocations remain unmeasured.


Initial Release CI at db4752d0 (before additional native identity checks)
reported 6850, 8106, 10661, 16193, 25941, 46327 and 74965 ns respectively
for 1, 2, 4, 8, 16, 32 and 54 targets, zero ordinary new calls. See
[run 48908819614](https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/actions/runs/48908819614).
