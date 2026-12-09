# FERF-02A/B — Native reset and record injection static evidence

Status: VERIFIED_STATIC for the identified instructions and direct-call edges; runtime and offline execution gates remain open. Baseline: FERF-01 handoff 1b0c5ad3d28abe37f7d30545a971c27e161f2ada. No production hooks or code changes.

## Image identities

Owner-uploaded PE files, independently hashed in this session:
- OG SHA-256 de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1
- AE SHA-256 fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8

The AE upload actually matches the earlier historical hash, whereas the FERF-01 local AE image was 061c1ab3738612dbc46d748f02c27795a1003501c90c15d1e649d8a07fcbbb4e. Do not equate the images; revalidate these ranges against the local image. All addresses are RVAs. Evidence obtained through PE section parsing, direct E8 target scan, and disassembly; not a complete indirect-call inventory.

## Reset chain

| Role | OG | AE |
|---|---:|---:|
| Head-part update loop | 0x685A60 | 0x6E86F0 |
| Caller from animation update | 0x6861D2 | 0x6E90B3 |
| Other direct caller, DL=1 | 0xD39740 | 0xC348C0 |
| Reset call 1 | 0x685B56 | 0x6E87F4 |
| Reset call 2 | 0x685BC8 | 0x6E886A |
| Reset helper | 0x678E40 | 0x6DE390 |
| Extra-data lookup | 0x1B97A10 | 0x16BD5D0 |
| Base-position accessor | 0x6845B0 | 0x6E7360 |
| Normal reset commit call | 0x678F68 | 0x6DE47E |
| Normal commit helper | 0x1BC3540 | 0x16E4F60 |
| Feature reset commit call | 0x678F25 | 0x6DE456 |
| Feature commit helper | 0x1BC3650 | 0x16E5060 |
| Call to batch wrapper | 0x685C0F | 0x6E88B1 |
| Batch wrapper | 0x685C80 | 0x6E8920 |

The loop enumerates node+0x128 / count at +0x132, resolves geometry through virtual slot +0x50, obtains morph data (OG 0x687D80 / AE 0x6EA7B0), and checks the extra-data lookup before resetting or dispatching. Reset helper resolves a geometry interface via virtual slot +0x58, obtains extra data by a fixed name handle (OG 0x5A00EF0, AE 0x3216E00), and obtains a pointer from extraData+0x18 using the accessor. The pointer is passed as the source to the normal commit helper, or to the feature commit helper with a zero-initialized auxiliary array. This is consistent with ARDEP's documented FOD positions layout; independently verify RTTI/name and resource identity in the live process. This establishes a base-position-to-dynamic reset path, not an immutable original asset basis.

## Conditional execution and lifecycle

Both loops have equivalent branches. Let forceReset be the low byte of the second argument, flag0 = node+0x17C bit0, flag8 = node+0x17D bit0, and didReset be the local first-reset marker.

- First reset when forceReset != 0 or flag0 is set. After the call the loop clears bit0 and marks didReset; this marker records an attempted reset, not proof that the helper committed. The helper can return early if either interface or extra data is null.
- Second reset if flag8 is set and didReset is false.
- Subsequent flag7/distance logic can skip batch dispatch even after reset. At loop exit flag8 may be cleared. Do not equate a render frame with a geometry update or assume an unconditional reset.
- The normal animation caller passes the result of the animation update or dirty byte (+0x2D8), not an unconditional true. Other direct caller sets DL=1.
- The Single wrapper has a separate path; no reset is established there. Do not inject it until its incremental semantics are known.
- A reset may be observed without a subsequent batch. Clear generation-scoped proxy contribution bookkeeping on proven reset, not merely on nonzero inputs. A reset attempted but not committed must not mint an eligibility token.

Required next evidence: read-only observation of reset commit, batch start/end, object generation, same geometry identity, exact buffer identity and position fingerprints, and zero-channel transitions. Determine scheduler/lock boundaries and intervening writers. Do not read raw geometry pointers outside the verified lifetime or lock. Use bounded thread-local update context or equivalent validated mechanism, not a global last-reset pointer.

## Record consumer and injection traps

| Role | OG | AE |
|---|---:|---:|
| ApplyMorphs | 0x683C90 | 0x6E6980 |
| Record append | 0x683D7C | 0x6E6A6E |
| Weight append | 0x683D8B | 0x6E6A79 |
| Auxiliary lookup | 0x683D90 | 0x6E6A80 |
| Auxiliary advance | 0x683DB4 | 0x6E6A9E |
| Resolved-count zero branch | 0x683DD7 | 0x6E6AC7 |
| Geometry Evaluator CALL | 0x683DFB | 0x6E6AE9 |
| Geometry Evaluator | 0x682290 | 0x6E53F0 |
| Third direct caller of evaluator | 0x6841C2 | 0x6E6F72 |

ApplyMorphs reserves 0x2E0 bytes of stack; record pointer array at rsp+0x130, weight array at rsp+0x50. Auxiliary pointers use a separate allocation sized by input count. Input index/weight arrays in batch wrapper are limited to 54 and single wrapper to 1. Native resolution scans 54 byte pairs at morphData+0x18 and converts the record index using the primary/secondary accessor. The output count is derived from the record pointer cursor. The output arrays must not be expanded in place.

Important:
1. When no input resolves to a native record, the inner evaluator call is skipped. This includes custom-only assets and all-zero inputs. Inner-call-only injection cannot implement the intended feature in those cases.
2. Native record and weight cursors advance only on a successful lookup. The auxiliary pointer cursor advances once per input, even for unresolved channels. Auxiliary comes from morphData+0x88 indexed by the original input channel; both evaluators consume it in parallel with the resolved record array. This is a static potential alignment hazard, not a demonstrated vanilla bug. Preserve native semantics on passthrough. Do not assume auxiliary entries can be compacted, reordered or copied without explicit mapping evidence.
3. Both evaluators have a type-0 DIFF branch with optional auxiliary processing (OG 0x68248C, AE 0x6E55EB) gated by auxiliary pointer, feature path and a global flag. The other branch uses base positions (OG 0x6824AF / AE 0x6E5611); do not generalize the DIFF-only probe to STAT/secondary records.
4. Prefer a scoped outer batch replacement candidate that receives original indices/weights and resource context and builds an independent validated record/weight/aux batch. Alternatively use the inner seam with scoped outer context plus a proven zero-resolved-record fallback. Never call original ApplyMorphs and then append a second absolute-weight evaluator pass. Unmodified native paths must remain passthrough. Require complete validated plan before any write. No automatic fallback after a partial write.

## Next local work

- Recheck all RVAs against the local 061c1ab3 AE image. Record hashes and exact ranges; no hash bypass.
- Extend Unicorn harness to execute both reset commit paths and evaluator normal/feature paths on both images. Use independently calculated packed-position oracle; distinguish expected quantization from drift. Run sequences on a nonzero basis and reset/no-reset paths.
- Trace native input-to-output resolution including unresolved channels, zero native records with nonzero source weights, zero inputs after active proxy, two HeadParts sharing names, DIFF/STAT mixed and auxiliary nonnull/null.
- Establish real resource owner and safe count/vertex domain, and preflight entire merged plan. Start with a bounded DIFF-only experimental scope, and fail closed on unsupported layouts/auxiliary feature paths, without suppressing vanilla behavior.
- Read-only isolated runtime observation of both reset sites and batch/single paths before any write-capable POC. Competing TRIEMF hook disabled; verify safe patch installation timing. Existing diagnostic only reports count; extend it to correlate call-site identity, reset commit, generation, and geometry input/output evidence.
- Only after the basis and lifetime gates pass, test a custom-only target with no native same-name record; prove unchanged source animation, single evaluation, no drift, neutral restoration and untouched unmatched head parts.

Verdict: reset implementation located, conditional ordering demonstrated statically; no claim of runtime stable-basis closure. Inner-call-only design insufficient. No game execution, Unicorn rerun, or production change in this research turn.
