"""Leakage, grouping, and auxiliary ledger tests on development-only fixtures."""
import pytest

import freeze87
import statistics87
import summarize_step87 as study
from step86 import manifest


def item(shape="x", group="a", dag="weighted", scenario="first"):
    return dict(shape_sha256=shape, group=group, dag_sha256=dag, input_sha256=scenario, split="holdout")


def test_lock_does_not_split_variants():
    assert freeze87.isolation([item(), item(scenario="second")], [item("old")]) == 1


@pytest.mark.parametrize("other", [item("old"), item(group="b", scenario="b"),
                                   item(dag="mutated", scenario="b"), item(),
                                   dict(item(), split="development")])
def test_reject_legacy_or_mixed_graphs(other):
    with pytest.raises(ValueError):
        freeze87.isolation([item(), other], [item("old")])


def test_numbered_edge_digest_matches_catalog():
    data = b"case a\ntask 0 5 1\ntask 1 2 1\nedge 0 1 8\nprocessor 0 0 1 1\n"
    info = dict(tasks="2", processors="1", edges="1", primary="0", work_mi="7",
                bytes="8", family="small", group="g", arrival="burst")
    assert manifest(data, {"a":info})[0]["shape_sha256"] == freeze87.graph_digest(2, [(0,1)])
    assert freeze87.graph_digest(2, [(0,1)]) != freeze87.graph_digest(2, [(1,0)])


def test_static_design_is_grouped_before_network_variants():
    inputs = {}
    for name, (base, family, seed, n, k, _, net, primary, _) in freeze87.expected().items():
        inputs[name] = dict(group=base, family=family, degree=k, tasks=n, topology=net,
                            primary=str(primary), seed=seed)
    assert len(inputs) == 184
    assert len({r["seed"] for r in inputs.values() if r["seed"]}) == 58
    assert {g:(len(v),len({inputs[i]["group"] for i in v}))
            for g,v in statistics87.strata(inputs).items()} == {
                "primary":(120,40), "target":(40,20), "small":(24,12),
                "large":(12,6), "montage":(16,4), "seismology":(12,3)}
    assert len(set(study.PAIRS)) == len(study.PAIRS) == 18
    assert all((a,b) in study.PAIRS for _,a,b in statistics87.PRIMARY)


def test_numeric_fallback_is_a_completed_trial(monkeypatch):
    row = dict.fromkeys(study.KEY, "0")
    row.update(case="one", bin="-1", lower="0", fast="0")
    controls = [dict(case="one", method=m, feasible=1, evaluated=1, lower=0, capacity=0,
                     slot=0, zero=0, numeric=1, records=0) for m in study.EXTRA]
    records = dict(controls=controls, positions=[row], positions_controls=[],
                   positions_slot=[dict(row, method="slot", action="numeric")])
    monkeypatch.setattr(study, "read", lambda _, k, h: iter(records[k]))

    def check():
        audit = {("one",study.core.label(m)): {"feasible":1} for m in study.core.METHODS}
        return study.verify_extra(None, {"one":{}}, audit)
    assert check()["one"]["evaluated"] == 1
    records["positions_slot"][0]["winner"] = "1"
    with pytest.raises(ValueError, match="slot position"):
        check()
