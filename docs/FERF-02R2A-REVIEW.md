# FERF-02R2A review corrections

[Independent GitHub review](https://github.com/wushen233/Fallout4ExpressionRetargetingFramework/pull/3#issuecomment-7588079720)

| Review item | Evidence |
| --- | --- |
| CSV row width | Schema 2 emits separate indices and weights and includes capture epoch, node, dispatch geometry and a HeadPart invocation token. The C++ test runner produces empty, mixed-snapshot and wrapped traces for the Python analyzer. |
| Scope | Both outer calls cover the native reset and HeadBatch siblings. The morph-data resolver anchors each visited part before the reset and batch decisions. |
| Integrity | The analyzer validates epoch, sequence, invocation multiplicity, phase, thread, site, parent, depth and root. Unlocated drops taint all retained scopes. A scope can survive a contiguous wrapped prefix with both endpoints intact. |
| Capture windows | Stop closes the epoch and snapshots its attempt count. Late exits cannot publish into a later window. A unique filename pair and manifest-last publication keep earlier evidence intact. |
| Installer | Windows executable fixtures exercise actual code pages, CALL forwarding, RIP rejection, suspend count restoration, target conflict, and fault-injected rollback and sticky residual state. |

## ABI and scope

The reviewed images are OG SHA-256 de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1
and Owner AE SHA-256 fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8.
Capstone and pefile were used for targeted caller and target inspection.

| Site | OG CALL RVA | AE CALL RVA | Arguments and result |
| --- | --- | --- | --- |
| AnimationUpdate | 6861D2 | 6E90B3 | RCX node, DL from R15B. Caller restores registers after return. |
| ForceResetUpdate | D39740 | C348C0 | RCX node from RAX, DL=1. Caller compares global state after return. |
| ResolveHeadPart | 685B08 | 6E87A6 | RCX shape. RAX is forwarded unchanged to the game, which stores and tests it. |

Update targets are 685A60 and 6E86F0. Resolver targets are 687D80 and
6EA7B0. The resolver CALL is inside the per-part loop. Its invocation ID
distinguishes iterations even when shape addresses repeat. Matching requires
the current anchor and the same reset shape within that update. Paths outside
the observed update and unmatched calls have unknown HeadPart identity.
Node, shape, commit geometry interface, dispatcher geometry, MorphData and
batch context remain distinct. SingleDispatch is outside reset/batch matching.

The prior ABIs remain intact. Reset forwards manager and shape. NormalCommit
forwards geometry, base and byte flag. FeatureCommit preserves the full
auxiliary pointer and fourth byte. HeadBatch forwards node and context.
Both dispatchers forward MorphData, count, indices, weights and geometry.
Runtime weight snapshots remain disabled in 0.2.3.

## Installer boundary

Windows x64 startup uses a preallocated snapshot buffer and dynamically
resolved NtQuerySystemInformation. The installer opens and identifies peers,
checks their contexts and IPs, compares thread sets, then verifies all CALL
targets again before patching. It checks cache flush, restored bytes and
page protection, with rollback for the failing site as well as earlier sites.
Residual uncertainty is sticky and potentially reachable trampolines remain
allocated. A resume failure terminates the isolated process. Hot restoration
is disabled.

The experiment assumes external tools and competing plugins do not create
or resume threads during the install. A remote thread created after the
final snapshot or external changes to a suspended context are outside that
scope. F4SE startup is the sole patch entry. Synthetic evidence leaves
the actual Fallout 4 install and scheduling behavior for this live experiment.
AE retains loader support and the audited map. The live experiment is OG-only.

[Windows system process information API](https://learn.microsoft.com/en-us/windows/win32/api/winternl/nf-winternl-ntquerysysteminformation)

## Gates

G1–G3 retain accepted offline evidence. G4 remains PARTIAL. G5-L0 passed
on OG for 0.2.1. The 0.2.3 default-off pass and G5-L1/L2 remain NOT RUN.
L3/L4 are disabled. G6 remains NOT RUN. See the [isolated OG steps](FERF-02R2A-G5.md).
