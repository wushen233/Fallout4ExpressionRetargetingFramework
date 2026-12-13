# FERF-02R1 G5 preparation

Deployment gate: HOLD. The 0.2.1 DLL provides loader and image-gate diagnostics.
Both observer configuration switches are refused until a quiescent patch
window is established. The former patch and raw vertex-read paths are removed.

The offline trace prototype records seven site identities, scopes, nesting,
thread identifiers, argument tokens, and enter/exit events. CSV export copies
the synchronized bounded ring before formatting. Generation and buffer identity
remain UNKNOWN. No runtime capture integration or vertex sampling is enabled.
The synthetic transaction test checks rollback coordination. Win32 cache flush,
page protection, and trampoline lifetime still require an installer and tests.

G1–G3 retain their FERF-02 evidence scope. G4 remains partial. G5 and G6 are
NOT RUN. Non-null AE auxiliary evaluation and the complete secondary ABI
remain open.

The Windows x64 releasedbg candidate used VS 2022 and workspace CommonLibF4
dear-main. SHA-256:
`ff5592b1781245c39a754edd4eecdb71709eed699ddc309a3947a2d6c83eb155`.
The candidate declares OG 1.10.163 and AE 1.11.240 compatibility.

## Isolated OG load check

Stage the built DLL at Data/F4SE/Plugins/FERF.dll in the isolated OG overlay.
Stage config/FERF.ini at Data/F4SE/Plugins/FERF/FERF.ini with both switches zero.
Start a fresh OG 1.10.163 process through F4SE with TRIEMF absent. Inspect the
F4SE log directory under Documents/My Games/Fallout4/F4SE for the FERF version,
image fingerprint result, and observer-disabled entry. Preserve the log and
exit normally. Remove the isolated overlay to restore the baseline.

The dialogue, blink, idle, save-load, rebuild and exit trace sequence requires
an observer-enabled build after the installation gate is cleared.
