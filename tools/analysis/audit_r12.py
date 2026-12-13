import hashlib
import json
import sys
from pathlib import Path

root = Path(sys.argv[1])
commit = "20df48d34757ca060b89a0962a1537cff3153ca4"
dll = (root / "R12.dll").read_bytes()
if hashlib.sha256(dll).hexdigest() != "581d897b69eb7a28557a85b2fde5bfeb50ff3000d331909a3cae8e8be109d0b0" or commit.encode() not in dll:
    raise ValueError("wrong DLL")
for session, budget, applied in [("oneB", 1, 1), ("boundB", 16, 16), ("strictP", 0, 28133), ("retryG", 0, 12782)]:
    path, = (root / session).glob("*.json")
    m = json.loads(path.read_bytes())
    d = m["retarget"]
    assert m["commit"] == commit and m["runtime"] == "1.10.163.0"
    assert d["measurement"] == "StrictCommit" and d["controlledBudget"] == budget
    assert d["controlledSelected"] == d["controlledPassed"] == applied
    assert not any(d[k] for k in ("controlledFailed", "stickyWriteDisabled", "recoveryFailed"))
    assert len(d["timingNs"]) == 18
    for stage in d["timingNs"].values():
        assert len(stage["buckets"]) == 14 and sum(stage["buckets"]) == stage["count"]
    w = {v["status"]: v for v in d["batchWitnesses"]}
    for v in d["batchWitnesses"]:
        if v["status"]:
            assert v["production"] == v["reference"] and v["actual"] == v["expected"]
            assert not (v["packedMismatch"] or v["floatMismatch"])
    if session != "strictP":
        assert d["recoveryPassed"] and w[3]["native"] and w[3]["actual"]
        assert (w[3]["sequence"] > w[1]["sequence"]) == bool(budget)
    if session == "retryG":
        assert w[3]["native"] == w[3]["production"] and not w[3]["active"]
        assert not w[3]["present"] & ((1 << 18) | (1 << 41))
        assert w[3]["sequence"] < w[0]["sequence"] < w[1]["sequence"]
        for key in ("resource", "epoch", "serial"):
            assert w[3][key] == w[1][key]
    print(session, applied, d["outsideCaptureApplied"], {k:v["sequence"] for k,v in w.items()})
