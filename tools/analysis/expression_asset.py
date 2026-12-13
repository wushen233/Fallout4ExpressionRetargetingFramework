import argparse
import hashlib
import json
import math
import re
import struct
from pathlib import Path

from tools.research.make_shinano_proxy_tri import records, fnv1a


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def single(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def unit(x):
    require(type(x) in (int, float) and 0 <= x <= 1, "weight")
    return single(x)


def graph(p):
    require(p["schema"] == 1 and p["qualification"] == "Shadow" and p["range"] == [0, 1]
            and p["actor"] == 20 and p["runtime"] == "1.10.163.0", "scope")
    unit(p["gain"])
    seen, targets, edges = set(), [], []
    masks = {"ReplaceMappedNative": 0, "AdditiveOverlay": 0}
    for c in p["channels"]:
        i, mode = c["source"], c["policy"]
        require(type(i) is int and 0 <= i < 54 and i not in seen and c["expression"], "source")
        seen.add(i)
        if mode == "PreserveNative":
            require(not c["edges"], "preserved mapping")
            continue
        require(mode in masks and c["edges"], "policy")
        masks[mode] |= 1 << i
        for name, gain in c["edges"]:
            require(name in p["targets"] and name, "unknown target")
            if name not in targets:
                targets.append(name)
            edges.append((i, targets.index(name), unit(gain)))
    require(0 < len(targets) <= 64 and len(targets) == len(p["targets"]) and len(edges) <= 3456, "registry")
    return list(masks.values()), [p["targets"][t]["delta"] for t in targets], edges


def fingerprint(p):
    masks, names, edges = graph(p)
    def bits(x):
        return struct.unpack("<I", struct.pack("<f", x))[0]
    words = [p["orderedTopology"], p["neutral"], *masks, bits(p["gain"])]
    for i,j,g in edges:
        words.extend((i, bits(g), *names[j].encode(), 0))
    return int(fnv1a(b"".join(struct.pack("<Q", x) for x in words)), 16)


def build(p, data, experiment=None):
    (replace, add), names, edges = graph(p)
    require(hashlib.sha256(data).hexdigest() == p["sha256"], "asset digest")
    v, t, _, table = records(data)
    end = 64 + 12*v
    require(0 < v <= 65535 and t and p["vertexCorrespondence"] == "identity"
            and int(fnv1a(data[64:end]), 16) == p["neutral"]
            and int(fnv1a(data[end:end+12*t]), 16) == p["orderedTopology"], "mesh identity")
    require(all(i < v for i, in struct.iter_unpack("<I", data[end:end+12*t]))
            and all(math.isfinite(x) for x, in struct.iter_unpack("<f", data[64:end])), "mesh data")
    require(len(set(names)) == len(names), "aliased targets")
    for name in names:
        require(re.fullmatch(r"FERF_[A-Za-z0-9_]+", name)
                and len([r for r in table if r[1] == name]) == 1
                and all(math.isfinite(r[2]) for r in table if r[1] == name), "record")
    for key in ("path", "headPart", "id"):
        require(re.fullmatch(r"[A-Za-z0-9_./-]+", p[key]) and ".." not in p[key]
                and not p[key].startswith("/"), "identifier")
    lines = ["[Diagnostics]", "EnableDispatcherHook=1", "EnableResetObserver=1", "EnableCapture=1",
             "CaptureWeights=1", "CaptureOnSave=1", "CaptureDurationMs=5000", "QualifyResource=1",
             "AllowVerifiedCET=1", "[Retarget]", "MeasurementMode=MultiProxy", "ExpressionSchema=1",
             "EnableRetargetExecutor=1", "EnableRetargetWrite=0", "EnableBatchCommitExperiment=0",
             "EnableControlledCommitExperiment=0", "EnableContinuousCommitExperiment=0",
             "EnablePersistentCommitExperiment=0", "TargetActorFormId=0x14", "RequireResetEachUpdate=1",
             "ProxySourceChannel=JawOpen", "MinimumStableUpdates=3", "ProxyRecordName="+names[0],
             "TargetShapeName="+p["headPart"], "ProxyTriPath="+p["path"], "ProxyTriSha256="+p["sha256"],
             "ProfileId="+p["id"], f"ReplaceMask={replace}", f"AdditiveMask={add}",
             f"OrderedTopology={p['orderedTopology']}", f"NeutralIdentity={p['neutral']}",
             f"BatchGain={unit(p['gain'])}", f"BatchEdgeCount={len(edges)}"]
    lines += ["EnableReplacementCommitExperiment=0", f"ProfileFingerprint={fingerprint(p)}"]
    if experiment:
        semantic = edges == [(2,0,1.),(44,1,1.)]
        transport = edges == [(41,0,1.),(18,1,1.)]
        split = replace == 1 << edges[0][0] and add == 1 << edges[1][0]
        overlay = semantic and not replace and add == (1 << 2 | 1 << 44)
        require(experiment in ("one", "bounded", "persistent") and
                names == ["FERF_Test_Mouth_Open", "FERF_Test_RUprLipUp"] and
                (semantic or transport) and ((p["gain"] == 0.25 and (split or overlay)) or
                (semantic and split and p["gain"] == 1)), "pilot only")
        lines[lines.index("MeasurementMode=MultiProxy")] = "MeasurementMode=ReplacementCommit"
        if replace == 1 << 41:
            lines[lines.index("ProxySourceChannel=JawOpen")] = "ProxySourceChannel=RUprLidDn"
        switches = ["RetargetWrite","BatchCommitExperiment","ReplacementCommitExperiment","ControlledCommitExperiment"]
        if experiment != "one":
            switches.append("ContinuousCommitExperiment")
        if experiment == "persistent":
            switches.append("PersistentCommitExperiment")
        for switch in switches:
            lines[lines.index("Enable"+switch+"=0")] = "Enable"+switch+"=1"
        lines.append("PersistentProxyGainPercent=25")
    return "\n".join(lines + [f"BatchEdge{k}={i},{names[j]},{g}" for k, (i,j,g) in enumerate(edges)])+"\n"


def verify(p, w):
    masks, names, edges = graph(p)
    require(w["reason"] == "none" and masks == [w["replace"], w["additive"]], "policy or rejected sample")
    values = [struct.unpack("<f", struct.pack("<I", x))[0] for x in w["inputs"]]
    present = w["present"]
    require(len(values) == 54 and 0 <= present < 2**54 and
            all(0 <= x <= 1 and (not x or present >> i & 1) for i,x in enumerate(values)), "inputs")
    positive = sum(1 << i for i,x in enumerate(values) if x)
    sums, replaced, contributing = [0.] * len(names), 0, 0
    for i,j,g in edges:
        sums[j] += values[i]*g
        if single(values[i]*g*unit(p["gain"])) > 0:
            contributing |= 1 << i
            replaced |= (1 << i) & masks[0]
    bits = [struct.unpack("<I", struct.pack("<f", min(1., x*unit(p["gain"]))))[0] for x in sums]
    if "contributing" in w:
        require(w["contributing"] == contributing, "contributing")
    kept = w["preserved"]
    require(w["positive"] == positive and w["weights"] == bits and
            w["active"] == sum(1 << i for i,x in enumerate(bits) if x), "weights")
    require(w["replaced"] == replaced and not kept & replaced and not kept & ~present
            and kept.bit_count() == w["retained"] and (kept | replaced).bit_count() == w["count"] > 0, "slots")
    require(w["native"] and w["filtered"] and w["candidatePacked"] and
            w["production"] == w["reference"] != 0 and w["actual"] == w["expected"] != 0
            and (replaced or w["native"] == w["filtered"])
            and (w["active"] or w["production"] == w["filtered"]), "hashes")


def verify_history(p, rt):
    require(rt["measurement"] == "ReplacementCommit" and not rt["stickyWriteDisabled"]
            and not rt["controlledFailed"] and not rt["recoveryFailed"], "session")
    require(rt["controlledPassed"] == rt["controlledSelected"] and
            rt["outsideCaptureApplied"] <= rt["controlledPassed"], "application counts")
    unique = {}
    for w in rt["replacementV2"]:
        seq = w["sequence"]
        require(seq > 0 and unique.setdefault(seq, w) == w and w["fingerprint"] == fingerprint(p), "identity")
    require(unique, "empty history")
    applied, recovered = [], []
    for seq, w in sorted(unique.items()):
        status = w["status"]
        if not status:
            require(w["reason"] != "none", "unclassified rejection")
            continue
        verify(p, w)
        require(status in (1,2,3) and w["preserve"] == ((1<<54)-1) ^ (w["replace"] | w["additive"])
                and w["pre"] == w["post"] == w["resource"] != 0 and w["depth"] == 1 and w["thread"]
                and w["basis"] and w["epoch"] and w["serial"] and w["nativePacked"]
                and not (w["failure"] or w["floatMismatch"] or w["packedMismatch"]), "domain")
        sources, addresses, handles = set(), set(), set()
        for j, slot in enumerate(w["slots"]):
            src, index, addr, name, bits, kind, scale, data, vertices, packed, runs, length, digest = slot
            require(0 <= src < 54 and src not in sources and index == j and bits == w["inputs"][src]
                    and addr and addr not in addresses and name and name not in handles and not kind
                    and data and 0 < packed <= vertices <= 8192 and 0 < runs <= vertices//4
                    and 6*packed+runs == length and digest and math.isfinite(struct.unpack("<f",struct.pack("<I",scale))[0]), "slot")
            sources.add(src)
            addresses.add(addr)
            handles.add(name)
        require(sum(1<<i for i in sources) == w["preserved"] | w["replaced"], "source coverage")
        if status == 1:
            require(w["active"] and w["actual"] == w["candidatePacked"] != w["nativePacked"], "application")
            applied.append(seq)
        else:
            require(w["actual"] == w["nativePacked"], "native recovery")
            if status == 3:
                recovered.append(seq)
    require(bool(applied) == bool(rt["controlledPassed"]) and bool(recovered) == bool(rt["recoveryPassed"]), "counters")
    return {"applied":applied, "recovered":recovered, "samples":len(unique)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("profile", type=Path)
    parser.add_argument("tri", type=Path)
    parser.add_argument("--experiment", choices=("one","bounded","persistent"))
    parser.add_argument("--manifest", type=Path)
    args = parser.parse_args()
    profile = json.loads(args.profile.read_bytes())
    ini = build(profile, args.tri.read_bytes(), args.experiment)
    if args.manifest:
        manifest = json.loads(args.manifest.read_bytes())
        require(manifest["runtime"] == profile["runtime"], "runtime")
        rt = manifest["retarget"]
        if rt["measurement"] == "ReplacementCommit":
            print(verify_history(profile, rt))
        else:
            require(rt["measurement"] == "MultiProxy", "mode")
            verify(profile, rt["replacementShadow"])
    print(ini, end="")
