# FERF 0.2.3 isolated OG experiment

G5-L1/L2 stays NOT RUN until the actual game log, matched capture files, and
observed exit are available. Use OG 1.10.163 (1.10.163.0), F4SE 0.6.23,
an isolated MO2 profile and a disposable test save. Leave TRIEMF and other
same-site hooks disabled. Start a fresh game process for each pass. Keep
CaptureWeights at 0. Vertex sampling and FERF geometry writes are disabled.

## A. Default-off load

1. Add the package as a standalone MO2 mod and enable it only in the isolated
   profile. The mod root contains F4SE. Virtual paths are
   Data/F4SE/Plugins/FERF.dll and Data/F4SE/Plugins/FERF/FERF.ini.
2. Keep the packaged default INI. Start the OG F4SE entry and check FERF.log
   under Documents/My Games/Fallout4/F4SE for v0.2.3, the OG profile, successful
   image verification and observer hooks disabled.
3. Confirm normal exit and retain the log separately. Expect no new trace.

## B. Minimum dispatcher experiment

With the game closed, replace the isolated overlay's FERF.ini with the
packaged FERF.Dispatcher.ini. Keep the destination filename FERF.ini.

    [Diagnostics]
    EnableDispatcherHook=1
    EnableResetObserver=0
    EnableCapture=1
    CaptureWeights=0
    CaptureOnLoad=1

1. Start OG F4SE and look for install status INSTALLED and site mask 060. An
   image verification, installation or listener failure ends the pass.
2. Load the disposable test save. Successful PostLoadGame starts the window.
   Observe idle/blink, vanilla dialogue and a camera change. Save to a
   disposable slot immediately after the target action to stop and export.
3. Preserve the new FERF-Trace-{GUID}.csv and matching FERF-Trace-{GUID}.json
   under Documents/My Games/Fallout4/F4SE, plus FERF.log. Verify the expected
   dispatch sites and at least one complete invocation. Then exit normally.

## C. Scoped reset and batch experiment

After B passes, close the game and use the packaged FERF.Scoped.ini as
FERF.ini. It enables both hook groups. Expect site mask 3FF. Repeat the
short capture and include a HeadPart rebuild if available. Use a second save
load to exercise independent capture epochs. PreLoadGame and PreSaveGame stop
and export the active window. Successful PostLoadGame starts another one.

Run the analyzer with the exact matching files.

    python trace_analyzer.py "FERF-Trace-{GUID}.csv" --manifest "FERF-Trace-{GUID}.json" --json trace-summary.json

Acceptance requires matching capture metadata, expected site mask and
source commit, and complete update scopes containing ResetCall1/2 and
HeadBatch. Verify positive correlatedHeadParts when both calls occur for the
same witnessed part. The native update can legitimately skip reset or batch.
Drops of unknown location invalidate completeness claims. A ring wrap may
retain complete scopes in its contiguous suffix. Capture again if relevant
rows aged out. Record clean exit, drops, and unresolved identities.

## Recovery

Stop the isolated pass on failure and preserve available logs. Residual
installation or failed thread resume requests process termination. Restore
the packaged default FERF.ini and disable the test overlay while the game
process is closed. Restart the isolated profile to confirm default behavior.
In-process hook recovery and hot removal are disabled.
