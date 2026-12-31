"""Step 8.6 regressions for the visit ledger, masks and paired timing protocol."""
import csv
from math import inf

import pytest

import summarize_step86 as study
from summarize_step82 import CLOCK, TIMING
from verify_step86 import check_matrix


def write(path, name, header, rows):
    with (path / f"{name}.csv").open("w", encoding="ascii", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=header.split(","))
        writer.writeheader()
        writer.writerows(rows)


def inputs(path):
    row = dict(case="chain", group="base", family="chain", topology="middle", arrival="na",
               speed="flat", layout="blocked", seed=86001, tasks=2, edges=1, processors=6,
               degree=1, max_indegree=1, target=0, actual=5, latency=0, work_mi=2, bytes=1,
               shared_edges=0, queued_hops=0, wait_s=0, makespan_s=10, primary=0)
    write(path, "inputs", study.INPUTS, [row])
    write(path, "rejected", study.REJECTED, [dict(case="bad", reason="latency", target=.1, actual=1)])
    return row


def fixture_rows(path):
    # One strict envelope in a supported bin, one thin-bin hit recovered by relax,
    # one additional subwindow and one tie in an unseen bin. P5 loses to L.
    cuts = dict(full=0, lower=1, capacity=2, tight=3, packed=3, fast=4, single=2, multi=2, relax=3)
    rows, audit = [], []
    for t in (0, 1):
        for p in range(6):
            first = t == 0
            l = not first and p == 5
            a = l or (not first and p == 1)
            b = a or (not first and p == 2)
            f = b or (not first and p == 3)
            rows.append(dict(case="chain", prefix=t, task=t, processor=p, visit=p, winner=0,
                             incumbent_s="" if p == 0 else 1 if first else 10,
                             lower_s=1 if first else 11 if l else 9,
                             eft_s=1 if first else 11 if f else 10,
                             lower=int(l), capacity=int(a), tight=int(b), fast=int(f),
                             multi=int(a), relax=int(b), bin=-1 if first else (-1, 9, 8, 10, 4, -1)[p],
                             shared=int(not first and p == 3), indegree=t, tight_numeric=0))
    for m in study.METHODS:
        v = dict.fromkeys(study.COUNTS, 0)
        v.update(case="chain", method=m, status="ok", feasible=12, evaluated=12-cuts[m],
                 lower=int(m != "full"), capacity=max(0, cuts[m]-1), makespan_s=10,
                 windows=int(m == "fast"), shared=int(m == "fast"), subwindow=int(m == "fast"))
        audit.append(v)
    write(path, "audit", study.AUDIT, audit)
    write(path, "positions", study.POSITIONS, rows)
    return audit, rows


@pytest.fixture
def raw(tmp_path):
    return (inputs(tmp_path), *fixture_rows(tmp_path))


def timings(path, mutate=None):
    for p in (1, 2):
        clock = dict(process=p, seed=study.SEED+p, resolution_ns=4, clock_num=1, clock_den=10**9)
        pairs = study.PAIRS if p == 1 else study.PAIRS[::-1]
        samples = []
        for j, (a, b) in enumerate(pairs, 1):
            for turn in range(1, 11):
                samples.append(dict(case="chain", process=p, pair=j, round=turn, a=a, b=b,
                                    order="AB" if turn % 2 else "BA", a_ns=15 if p == 1 else 9,
                                    b_ns=10, a_trials=0, b_trials=0, status="ok"))
        if p == 1 and mutate:
            mutate(clock, samples)
        write(path, f"clock{p}", CLOCK, [clock])
        write(path, f"timings{p}", TIMING, samples)


def test_round_trip_and_denominators(raw, tmp_path):
    timings(tmp_path)
    tables = study.summarize(tmp_path)
    assert len(tables["cases"]) == len(set(study.PAIRS)) == 14
    assert all(a.endswith(".light.cache") and b.endswith(".light.cache") for a, b in study.PAIRS)
    primary = tables["groups"][0]
    assert primary["median_ratio"] == 1.2 and primary["median_a_ns"] == 12
    assert primary["process_flip"] == 1 and primary["n_bases"] == 1
    gates = {(r["method"], r["level"]): r for r in tables["gates"]}
    a, b, c = gates["multi", 1], gates["multi", 2], gates["relax", 1]
    assert (a["arrived"], a["possible"], a["hits"], a["missed"]) == (4, 2, 1, 1)
    assert (a["thin"], a["thin_missed"], a["unseen"]) == (2, 1, 1)
    assert (b["possible"], b["arrived"], b["enabled"], b["miss_rate"]) == (1, 1, 0, 1)
    assert b["false_rate"] is None and c["thin_hits"] == 1 and c["missed"] == 0
    gains = {(r["a"], r["b"]): r for r in tables["gains"]}
    assert gains["tight", "fast"]["added_shared"] == 1
    assert gains["single", "relax"]["added"] == 1
    assert gains["fast", "multi"]["lost"] == 2


def test_gate_loss_before_second_stage(raw, tmp_path):
    *_, rows = raw
    rows[-3]["bin"] = 4
    write(tmp_path, "positions", study.POSITIONS, rows)
    _, _, (_, gates, _) = study.preflight(tmp_path)
    v = study.summarize_gates("chain", ["chain"], gates, "multi", 2)
    assert (v["arrived"], v["possible"], v["miss_rate"]) == (0, 0, None)
    assert (v["before_gate"], v["all_missed"], v["all_miss_rate"]) == (1, 1, 1)


@pytest.mark.parametrize("changes", [
    dict(visit=3), dict(incumbent_s=12), dict(task=0), dict(incumbent_s=""), dict(winner=3),
    dict(lower_s=11), dict(eft_s=10), dict(eft_s=inf), dict(bin=64), dict(multi=0),
    dict(tight=0), dict(relax=0), dict(processor=0), dict(indegree=0), dict(tight_numeric=1),
])
def test_corrupt_visit(raw, tmp_path, changes):
    *_, rows = raw
    rows[-5].update(changes)
    write(tmp_path, "positions", study.POSITIONS, rows)
    with pytest.raises(ValueError):
        study.preflight(tmp_path)


@pytest.mark.parametrize("change", [dict(feasible=15), dict(records=1), dict(status="failed"),
                                    dict(makespan_s=5), dict(feature_ns=-9), dict(queries=5),
                                    dict(evaluated=8), dict(subwindow=1), dict(trial_hops=1)])
def test_corrupt_audit(raw, tmp_path, change):
    _, audit, _ = raw
    next(v for v in audit if v["method"] == "multi").update(change)
    write(tmp_path, "audit", study.AUDIT, audit)
    with pytest.raises(ValueError):
        study.preflight(tmp_path)


@pytest.mark.parametrize("change", [None, dict(degree=-1), dict(target=inf), dict(primary=1),
                                    dict(max_indegree=0), dict(shared_edges=2), dict(edges=2)])
def test_bad_manifest(raw, tmp_path, change):
    row, _, _ = raw
    if change is None:
        write(tmp_path, "inputs", study.INPUTS, [row, row])
    else:
        write(tmp_path, "inputs", study.INPUTS, [dict(row, **change)])
    with pytest.raises(ValueError):
        study.preflight(tmp_path)


@pytest.mark.parametrize("field,value", [("seed", 0), ("order", "BA"), ("round", 5),
                                         ("b", "full.light.cold"), ("b_ns", 0), ("b_trials", 1)])
def test_corrupt_timing(raw, tmp_path, field, value):
    def mutate(clock, samples):
        (clock if field == "seed" else samples[0])[field] = value

    timings(tmp_path, mutate)
    with pytest.raises(ValueError):
        study.summarize(tmp_path)


def test_censored_pair_skips_only_that_comparison(raw, tmp_path):
    timings(tmp_path, lambda _, rows: rows[0].update(a_ns=3, status="below_resolution"))
    groups = study.summarize(tmp_path)["groups"]
    assert groups[0]["median_ratio"] is None and groups[0]["missing"] == 1
    assert groups[1]["median_ratio"] == 1.2
    with pytest.raises(ValueError, match="primary matrix"):
        check_matrix(study.read_inputs(tmp_path))


def test_high_shared_intersection():
    mask = (0, 0, 0, 0, 0, 1, 0, 0, 0)
    masks = {"A": {(mask, True, True): 3, (mask, False, True): 2, (mask, True, False): 5}}
    v = study.gains("g", ["A"], masks, "tight", "fast")
    assert (v["added"], v["added_shared"], v["added_high"], v["added_high_shared"]) == (10, 5, 8, 3)
