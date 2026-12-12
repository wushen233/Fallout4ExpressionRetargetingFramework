# FERF-02R2 Trace Protocol

## CSV

The first line is a summary:

```text
published,<count>,dropped,<count>,overwritten,<count>
```

The header is:

```text
sequence,event_id,scope,parent_scope,nesting,thread,site,enter,shape,geometry,
morph_data,base,resource_arg,aux,count,flag,native_snapshot,indices,weights,
generation,buffer
```

`event_id` links an entry and its matching exit. `scope` identifies the root
call tree on a thread. `parent_scope` is zero at a root event. `nesting` is the
depth within that root. Tokens are opaque values and must not be dereferenced by
the analyzer.

The ring is bounded at 1024 events. A busy producer drops its event and
increments `dropped`. Wraparound increments `overwritten`. A scope with unequal
entry and exit sets is incomplete and must not be used as proof of a complete
call sequence.

## Export

`FERF-Trace.csv` and `FERF-Trace-Manifest.json` are written under:

```text
Documents/My Games/<F4SE save folder>/F4SE/
```

The manifest records plugin version, runtime, capture mode, event count,
dropped events, and overwritten events. Export runs in the F4SE message handler,
outside the detour hot path.

## Analyzer

```powershell
python tools\analysis\trace_analyzer.py "$env:USERPROFILE\Documents\My Games\Fallout4\F4SE\FERF-Trace.csv" --json trace-summary.json
```

The analyzer reports site counts, complete and incomplete scopes, reset/batch
correlation, missing entry/exit pairs, thread distribution, reentrant rows,
duplicate shape and geometry tokens, unknown identities, and out-of-order rows.
It correlates events by scope, thread, sequence, and event ID. It does not infer
cross-thread order from adjacent CSV lines.
