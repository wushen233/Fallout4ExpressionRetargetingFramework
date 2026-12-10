# FERF-03C-R3 — topology evidence and plan counter semantics

Baseline 5092a96c. Three corrected-config OG epochs established 57 scoped
record/prefix/aux/locked-basis matches, but all topology gates false.
0.3.2's 60 process-lifetime candidateShadowPlans were pre-gate builds.

0.3.3 retains actual TRI ordered uint32 indices and validates their range.
Bounded CPU index comparison requires matching vertex and triangle counts,
readable CPU data, no invalidCpuData/pendingCopy, zero dataOffset (nonzero
offset semantics still unproved), exact 16/32-bit byte length within capacity,
and unchanged selected buffer metadata before/after read. No new native
hooks or GPU readback. The only passing topology result is exact ordered
indices plus expected hash. Oriented and unoriented triangle multisets
preserve multiplicity and are diagnostic only, not write authorization.
No vertex remapping or topology gate weakening.

Site18 TopologyBuffer and site19 TopologyCompare are siblings of RetargetPlan
under BatchDispatch. Analyzer reports actual metadata, comparison reason,
hashes, first mismatch, widths and domain; scope and geometry association
required. Status 0 means not attempted, 1 exact, 2 oriented multiset,
3 unoriented multiset, 4 connectivity different, 5 invalid index, 6 domain
mismatch, 7 no renderer, 8 no index buffer, 9 no CPU data, 10 invalid CPU,
11 pending copy, 12 offset unqualified, 13 invalid size, 14 unreadable,
15 metadata changed, 16 bound exceeded. Metadata recheck is not a lifetime
guarantee or proof of the active GPU index domain. No GPU resource mapping
or pointer mutation.

Process counters: builtShadowPlans after actual BuildAdditivePlan, candidate
after final gates, rejectedPlans for positive active target dispatch failing
final gates. Zero-native path builds a read-only plan when supported.
Counters include capacity-omitted scopes; qualifiedShadowPlans and writes
remain zero. Actual HDPT, resource origin, ownership/generation and shared
synchronization interval remain open. The experiment config now matches
the observed Shinano_Head and temporary LUprLidDn driver. Keep original local
TRI overlay; no model resources are bundled.
