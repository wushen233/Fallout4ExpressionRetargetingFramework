# FERF-03B live resource and basis qualification

## Accepted evidence

FERF-03A passes on the observed OG FeatureCommit route. Three accepted 0.2.4
windows contain 24,516 retained rows, 315 complete updates and 2,199 strict
witnesses with valid weights, without drops, overwrites or lost scopes.
JawOpen appears 260 times in Epoch 1. The same 52-value sequence recurs on
five geometry/MorphData pairs. These are repeated inputs across parts.
The original trace files are left in their original location.

[Independent acceptance](https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/pull/3#issuecomment-7590578076)

Epoch 1 was parsed and replayed through the C++ Graph and BatchPlanner with
a synthetic resource catalog. The CSV SHA-256 is
6875e3121519844787f05821c11baf1c95f6ae43b38cb4af933b51f526f5867b.
Both Additive and ReplaceMapped preserve the order and weights of retained
native contributions. The 733 vectors include 260 positive JawOpen inputs,
473 omissions and no explicit JawOpen zero. Synthetic regressions exercise
explicit zero and zero input separately. The run validates weight handling,
not live record lookup. Native pointers and model data are excluded from
the replay.

## OG qualification points

| Site | OG RVA | Purpose |
| --- | ---: | --- |
| Evaluator call inside ApplyMorphs | 683DFB | Observe actual resolved record count, Geometry and caller-owned auxiliary slot prefix. |
| FeatureCommit X/Y/Z writers | 1BC3708 / 1BC372B / 1BC374E | Compare a first-vertex component after each native packed write while its caller still holds the geometry lock. |

The new sites have an explicit OG code fingerprint gate. FeatureCommit
acquires the geometry+178h lock at 1BC368A and releases it after the
position writers and feature-specific operations. Each writer uses a
12-byte source stride, destination stride from geometry metadata, and
the caller's 16-bit count. At nonzero count it already reads the first
float and writes the first 16-bit word. The optional observer reads
those same in-bounds operands before and after the native call, inside
that lock. It forwards all arguments and preserves the native return.
Expected packing follows the OG integer sign, range and rounding
operations at 1BC40C0, including its x64 shift behavior. These three
samples qualify one vertex at commit time. Basis persistence through
the evaluator boundary and a full-model basis proof remain open.

The evaluator forwards count, record array, auxiliary array, weights and
geometry. At 683CC7 the audited caller allocates eight bytes per input
and initializes one auxiliary pointer slot for each input. Resolved
count is bounded by input count. The observer counts non-null addresses
in the consumed prefix while the array is owned by that synchronous
call. It does not read the auxiliary objects or record payloads.
Reset FeatureCommit's auxiliary pointer and evaluator auxiliary entries
have different roles. A non-null evaluator array permits all-null slots.
A non-null slot does not identify which record actually took the
feature-gated auxiliary branch. Unresolved inputs can advance only the
auxiliary cursor, so the native pairing remains untouched.

Resolver return equals Dispatch MorphData is a synchronous association
check. It does not supply Actor identity, retain an owner, validate a
primary table or prove Generation. The Observer reports evaluator count,
not resource table capacity. No record pointer or opaque token is used as
a persistent cache key. Thread-local context lasts only for native calls.

## Owner procedure

1. In the existing isolated OG profile, replace FERF with the 0.2.5
   package while the game is stopped. Use the packaged qualification INI
   as Data/F4SE/Plugins/FERF/FERF.ini. Keep TRIEMF disabled.
2. Start OG F4SE and check FERF.log for version 0.2.5, successful image
   verification and installed mask 3FFF. This pass targets the new
   resource and basis fields. Prior weight acceptance need not be repeated.
3. Load the disposable test save, save to a disposable slot to start a
   short window with the desired head visible, then save again or begin
   loading the test save to export. Copy FERF.log and the matching
   FERF-Trace CSV and JSON from Documents/My Games/Fallout4/F4SE.
4. Run the bundled analyzer with the matching manifest.

       python trace_analyzer.py "FERF-Trace-{GUID}.csv" --manifest "FERF-Trace-{GUID}.json" --json qualification-summary.json

5. Review resourceWitnesses for matching resolver/evaluator geometry,
   record count, non-null auxiliary slot count, and all three
   basisFirstVertex components. Preserve mismatches and unknowns as
   evidence. Exit and restore the default INI after the pass.

## Mouth proxy asset and write gate

The package includes an original four-vertex offline TRI and manifest
with topology, neutral and TRI digests. Its only record is
FERF_Test_Mouth_Open. At weight 1 its vertex 3 moves -0.25 on Z.
It is not an installable Actor head. A live asset still needs an
identified Actor form and HeadPart form, matching neutral NIF/TRI
and stable ordered topology. Use the Owner's working mesh/TRI exporter
for that asset. Duplicate the actual neutral shape into a relative
FERF_Test_Mouth_Open shape key, preserve vertex count and order, and
move only the lower mouth/jaw region. Export the expression TRI
against the same neutral mesh and keep all tested native keys.
Supply the original and edited TRI, NIF paths and target FormIDs for
resource validation. The offline fixture does not authorize replacing
any installed resource.

G6 write-capable execution remains blocked pending real binding,
ownership and generation, geometry domain, topology, stable basis at
evaluation and feature/auxiliary qualification. No game-side proxy
executor is wired. OG qualification is opt-in and AE remains loader-only.
