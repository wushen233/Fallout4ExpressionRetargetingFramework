# FERF-02R2 Hook Installation

Status: Win32 synthetic installer **VERIFIED_OFFLINE**, Fallout 4 live
installation window **UNKNOWN**. The shipped configuration keeps observers
disabled.

## Mechanism

`ferf::hook::Transaction` owns the requested CALL-site patches for one plugin
load. It performs these steps:

1. Read every target CALL and verify `E8 rel32` reaches the audited function.
2. Allocate and write a 14-byte absolute trampoline for every site.
3. Enumerate all other threads in the current process and suspend them.
4. Re-enumerate until no new thread appears across a pass.
5. Re-read every CALL and fingerprint after quiescence.
6. Patch all CALL sites with `VirtualProtect`, `FlushInstructionCache`, and
   byte verification.
7. Report `INSTALLED`, `ROLLED_BACK`, `PREFLIGHT_FAILED`, `QUIESCE_FAILED`, or
   `PARTIAL`.
8. Resume the suspended threads.

The installer retains original CALL bytes. A rollback restores every applied
site while the same threads are suspended. Trampolines are released only after
all patches have been verified restored. A residual patch keeps its allocation
alive.

## Ownership

FERF installs only when the profile image, function prologues, and CALL targets
match the audited OG 1.10.163 or AE 1.11.240 identity. A changed CALL target or
prologue is rejected before any write. TRIEMF and FERF target overlapping OG
ApplyMorphs sites, so a competing patch causes preflight failure.

## Tests

The Windows test fixture allocates executable code, starts a worker inside a
synthetic CALL loop, installs a detour while the worker is suspended, verifies
detour forwarding, checks the page protection after installation, restores the
site, and verifies a wrong-target conflict is rejected. The transaction mock
also covers allocation failure, target changes, write failure, rollback
failure, and partial state.

The remaining uncertainty is external to the synthetic test: the Fallout 4
thread set, scheduler, and plugin-load timing have not been observed under a
live runtime. The first live run must use both observer switches at zero.
