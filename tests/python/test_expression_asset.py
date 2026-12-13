import json
from pathlib import Path

import pytest

from tools.analysis.expression_asset import graph, verify


def profile():
    return json.loads(Path("config/shinano-split.json").read_bytes())


def test_shadow_split():
    p = profile()
    for jaw, lip in [(1, 0), (0, 1), (1, 1), (0, 0)]:
        inputs = [0]*54
        inputs[2], inputs[44], inputs[41] = jaw*0x3f800000, lip*0x3f800000, 0x3f800000
        w = dict(reason="none", replace=4, additive=1 << 44, inputs=inputs,
                 present=4 | 1 << 44 | 1 << 41, positive=jaw*4 | lip << 44 | 1 << 41,
                 preserved=(1-jaw)*4 | 1 << 44 | 1 << 41, replaced=jaw*4, retained=3-jaw, count=3,
                 native=1, filtered=1+jaw, candidatePacked=3, production=1, reference=1,
                 expected=4, actual=4, active=jaw+2*lip, weights=[jaw*0x3e800000,lip*0x3e800000])
        verify(p, w)
        for field in ("replace", "active", "preserved", "replaced", "positive", "reference", "actual"):
            with pytest.raises(ValueError):
                verify(p, dict(w, **{field: w[field] ^ 1}))


def test_shadow_schema():
    for key, value in [("qualification","Write"), ("actor",21), ("gain",float("nan"))]:
        with pytest.raises(ValueError):
            graph(dict(profile(), **{key:value}))
    p = profile()
    p["channels"][0]["source"] = 44
    with pytest.raises(ValueError):
        graph(p)


def test_registry_limit_and_order():
    from tools.analysis.expression_asset import fingerprint
    p = profile()
    initial = fingerprint(p)
    p["channels"].reverse()
    assert fingerprint(p) != initial
    for i in range(62):
        p["targets"][str(i)] = {"delta": f"FERF_{i}"}
        p["channels"][1]["edges"].append([str(i), 0.25])
    assert len(graph(p)[1]) == 64
    p["targets"]["extra"] = {"delta": "FERF_64"}
    p["channels"][1]["edges"].append(["extra", 1])
    with pytest.raises(ValueError):
        graph(p)


def test_comparison_fingerprints():
    from tools.analysis.expression_asset import fingerprint
    profiles = [json.loads(path.read_bytes()) for path in Path("config").glob("shinano-*.json")]
    assert len({fingerprint(p) for p in profiles}) == len(profiles) >= 4
