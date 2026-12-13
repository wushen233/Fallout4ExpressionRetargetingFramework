# FERF-03C-R5 — observed resource chain and lifecycle boundaries

R4 exact 57/57 CPU topology and basis, 55 complete-scope candidates,
58/60 process candidates; no writes. R5 remains strictly read-only.

## OG resolver evidence

Owner OG image SHA256 de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1.
Resolver 687D80 calls 1B97A10 with fixed-string global 5A00EA0,
reads extra+18 then calls 67EBD0. That function attempts holder+18 lock
via CMPXCHG; follows holder+10 -> link+18 -> middle+20 -> owner+58
to MorphData, increments refcount at +8, and releases its holder lock.
Resolver decrements temporary MorphData refcount before RTTI check and
return. Thus return pointer is not a retained reference for FERF.
Extra lookup 1B982B0 uses container+18 read lock, with list+0 and count+10;
1B969F0 compares fixed-string leaves. FNV regions:
687D80/89 A3E58115FCB0F27A; 67EBD0/C3 CFA8745A98CE5DAC;
1B97A10/44 A1351A896CB56FC2; 1B969F0/A8 E5BB8B10E16BE25C;
1B982B0/C5 E2958C95995B1277. No engine bytes included.

## Observations and gate

Bounded raw snapshots of the above chain at resolver return, dispatch entry,
native geometry-lock decode, and dispatch return; no added engine lock,
retention, reference count mutation or hook. Check selected metadata twice
and sample positive native refs; only evidence, not a lease. Compare
FMD/table/primary/record payload anchor at entry/locked/return. Observed
binding tuple includes node, geometry, chain, animation/resource entry,
table/primary/count/record/payload, renderer/index/CPU data/dynamic basis.
Matching snapshots do not prove lifetime or exclude ABA between observations.
No claim of native generation or loaded file provenance. R5 candidate now
requires consistent chain, anchor and current load epoch; no locked evidence
means zero-native remains hypothetical built plan, not candidate. Three
stable observed updates required; failed observation or target update without
observation invalidates stability. Capture gaps are not continuous monitoring.

PreLoad, PostLoad and NewGame invalidate observed binding independently of
capture flags. Failed load remains blocked; save alone does not invalidate.
LifecycleEpoch and ObservationSerial are FERF counters, not native generation.
DeclaredHeadPart scans bounded NPC base/faceNPC lists and extra parts for
normalized configured TRI path in three morph slots. It excludes mutable
alternate list map, race defaults, runtime attachment provenance; a unique
declaration is only a candidate HDPT, never actual HDPT identity.

Sites20/21/22: declared candidate, four chain phases (flag high nibble phase,
low nibble status), lifecycle binding. Analyzer requires complete root, strict
batch, geometry/part association, stable paired fields and plan alignment.
Exported chain fields subset; container/animation comparison remains internal.
All identity/ownership/synchronization qualification and write gates false.
Native holder lock release vs evaluator geometry lock remains unresolved; do
not acquire holder lock inside geometry lock. Actual CET numerical qualification
and safe application design remain separate.

## Owner test

Use same corrected Shadow INI, local TRI, OG and CET. Capture 2 saves, reload
the same save without restarting game, then capture 2 more saves. Send log and
matched CSV/JSON pairs from before and after load. Do not change model or enable
write. Compare lifecycle epoch, serial, three-update warmup and chain statuses.
