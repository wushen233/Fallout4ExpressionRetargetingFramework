# FERF-03C-R4 — OG CPU index source vs GPU offset

R3 live baseline 5502e92a: three epochs, 24,420 rows, 117 complete roots,
57 target witnesses, all status12 OFFSET_UNQUALIFIED. CPU buffer data
exists, dataSize=26208 (4368*3*2), capacity=26368, GPU offset=0x545AB00,
heapAllocated=true, invalidCpuData=false, pendingCopy=false. No actual
index comparison attempted. Ordered TRI hash F2B0E3A661DAC39E.
60 process built/rejected, 0 candidate/qualified/writes.

## OG static evidence

Owner-provided OG EXE SHA256
de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1.
RVA 1D0C06F..1D0C08C: TriShape+10 indexBuffer, Buffer+48 into R9D
(IASetIndexBuffer Offset), Buffer+0 into RDX, format R8D=39h (R16_UINT),
ID3D11DeviceContext vtable+98. Additional paths 1D0C206 and 1D0C338
(the latter format 2Ah R32_UINT). RVA 1D4B413..1D4B42E: memcpy_s import
IAT 2C18048 receives source R8=[Buffer+8], size R9D=[Buffer+34];
destination is mapped staging buffer plus staging cursor.
RVA 1D4B470..1D4B4C2: CopySubresourceRegion vtable+170 receives
destination GPU buffer [Buffer+0], destination X [Buffer+48].
The CPU pointer and GPU offset are distinct, not CPU suballocation terms.

Runtime fingerprints (FNV1a64): 1D0C06F extent 1D = 464C44F2A919912A,
1D4B413 extent 1B = 91E3474727E206E9, 1D4B470 extent 52 = 60CBD112078E8A60.
Recomputed from the owner's actual OG executable; the AE executable
has different bytes at all three positions. This is an OG-only witness.
0.3.4 checks them against live image; nonzero offset is permitted for
CPU comparison only with audited layout, heap allocation, GPU buffer,
no pending requests/copy, valid CPU data, exact count/size/capacity and
alignment. Read from CPU data directly, never data+GPU offset. Metadata
recheck includes GPU pointer, CPU pointer, sizes, offset and pending flags.
The full ordered index comparison remains unchanged. No GPU map, new hook
or mutation. New flags bit8 pendingRequests, bit16 audited layout,
bit32 GPU buffer present. Runtime exact CPU index equality would be
bounded evidence only; active GPU binding/ownership/HDPT/generation and
synchronized write interval still unproved. Qualified and writes remain zero.

Unit regression uses observed dimensions with synthetic pointer, checks
nonzero offset without fingerprint, pending/invalid CPU, capacity,
address overflow and misalignment. Same isolated OG configuration and
local TRI overlay for next live capture. No game bytes distributed.
