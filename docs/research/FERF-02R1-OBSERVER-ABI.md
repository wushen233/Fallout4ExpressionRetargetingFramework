# FERF-02R1 Observer ABI

Verified static evidence comes from the hash-identified OG `de0d932e…` and installed AE `fdcef37…` research copies. Inspect the following RVAs with `tools/research/pe_probe.py IMAGE --rva RVA --disasm COUNT`.

| Observer | OG CALL | AE CALL | Windows x64 inputs |
|---|---|---|---|
| ResetCall1 | `0x685B56` | `0x6E87F4` | RCX manager, RDX shape |
| ResetCall2 | `0x685BC8` | `0x6E886A` | RCX manager, RDX shape |
| NormalCommit | `0x678F68` | `0x6DE47E` | RCX geometry interface, RDX base positions, R8B flag |
| FeatureCommit | `0x678F25` | `0x6DE456` | RCX geometry interface, RDX base positions, R8 auxiliary buffer pointer, R9B flag |
| HeadBatch | `0x685C0F` | `0x6E88B1` | RCX node, RDX pointer to caller-stack batch context |
| BatchDispatch | `0x685E0E` | `0x6E8CDB` | RCX morph data, EDX count, R8 index array, R9 weight array, stack geometry |
| SingleDispatch | `0x685EA2` | `0x6E8D62` | Same argument layout with count one |

Every listed caller ignores the return register, supporting void forwarding at these sites. This does not establish return contracts for other callers. The fifth argument to ApplyMorphs is at caller RSP+0x20 before CALL and callee RSP+0x28 at entry. SingleDispatch passes two one-element stack slots.

FeatureCommit saves R9B at OG `0x1BC3653` and AE `0x16E5063`, and moves all of R8 to RDI at OG `0x1BC3687` and AE `0x16E508A`. NormalCommit reads only R8B at OG `0x1BC356A` and AE `0x16E4F8A`. Use an unsigned byte for each flag to preserve its full observed input width. The reset helper obtains the commit geometry interface through a virtual call at slot +0x58. Trace the original shape and the interface as separate opaque identities. The base, auxiliary and dynamic buffers have distinct roles. In particular, the auxiliary pointer is not the dynamic position buffer.

The forwarding regression calls through each commit function-pointer type with distinct opaque pointers and a nonzero flag. The feature case requires the original nonnull auxiliary pointer and exact fourth byte to reach the target. It exercises forwarding in a host C++ process.
