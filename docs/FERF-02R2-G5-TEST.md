# FERF-02R2 G5 Test

## Gate

G5-L0 is accepted from the owner's 0.2.1 log. G5-L1/L2 are implemented but
**NOT RUN**. The 0.2.2 observer package remains HOLD because the live Fallout 4
thread quiescence window and the real installer need runtime evidence.

The review package is `build/FERF-0.2.2-OG-Review-Candidate.zip` with DLL
SHA-256 `3b9de2f302b593bdb2cd0f0359f9c0d507a3b515f3cca70e55eb6aa335b885b6`.
Package SHA-256 `93b69b73c246184316e4bed94231e8dedb1e8c1bec2bd01bb34d77238f43a1a7`.

## Stage A: load check

Use an isolated OG overlay. Place `FERF.dll` at
`Data/F4SE/Plugins/FERF.dll` and `FERF.ini` at
`Data/F4SE/Plugins/FERF/FERF.ini`.

Both `EnableDispatcherHook` and `EnableResetObserver` must be zero. Start one
fresh OG 1.10.163 process through F4SE with TRIEMF absent. Expect:

```text
[FERF] v0.2.2.0
[FERF] runtime image fingerprints verified for OG 1.10.163
[FERF] observer hooks disabled
```

Exit normally. Preserve the F4SE log.

## Stage B: observer review

After Stage A passes, review the Win32 synthetic transaction result and the
thread-quiescence evidence in this document. Do not enable observers merely
because plugin-load logging succeeded.

If the owner accepts the remaining live timing risk, use an isolated profile
with `EnableDispatcherHook=1`, `EnableResetObserver=1`, `EnableCapture=1`, and
`CaptureWeights=0`. This is a test configuration, not a production default.

## Trace sequence

1. Load the designated test save.
2. Stand in third-person Idle for several seconds.
3. Allow automatic blinking.
4. Trigger native dialogue or an NPC conversation.
5. Switch between first- and third-person views.
6. Save, or load a second designated save, to trigger CSV export.
7. Exit normally.

Collect `FERF-Trace.csv`, `FERF-Trace-Manifest.json`, and `FERF.log` from
`Documents/My Games/Fallout4/F4SE/`. Run the analyzer and retain its JSON
summary.

## Acceptance

- No detour changes a native return value or argument.
- Event scopes contain paired enter/exit rows.
- Reset and batch events have observable ordering.
- Dropped/overwritten counts and unknown identities are reported.
- No geometry write or proxy morph is performed.
- The log shows installation state and any rollback or conflict reason.

## Failure recovery

Exit the game. Remove the isolated FERF DLL and configuration. Restore the
previous isolated profile. Do not use a hot-unpatch or keep a partially patched
process alive.
