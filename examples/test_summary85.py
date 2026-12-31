"""Regression tests for the Step 8.5 gate denominators and paired protocol."""
import csv
from itertools import product

import pytest

import summarize_step85 as study
from summarize_step82 import CLOCK, TIMING
from verify_step82 import TRIALS


def write(directory, name, header, rows):
    with (directory / f"{name}.csv").open("w", newline="", encoding="ascii") as f:
        writer = csv.DictWriter(f, fieldnames=header.split(","))
        writer.writeheader()
        writer.writerows(rows)


@pytest.fixture
def fixture(tmp_path):
    cases = {i: dict(family=i, tasks="1", processors="6", shape="fork", topology="rack", seed="6101")
             for i in "ABC"}
    audit, trials, positions = [], [], []
    for i, m in product(cases, study.METHODS):
        # P0 sets U=10, P1 loses to tight, P2/P3 to the additional subwindow.
        # P4 ties, P5 fails the lower bound. Multi skips P3 at the first gate.
        lower = int(m not in ("full", "ordered", "shadow"))
        envelope = sub = checked = scanned = 0
        for p in range(6):
            eft = 10 if p in (0, 4) else 11
            cut = p == 5 and lower
            if 0 < p < 5:
                h1, h2 = int(p == 1), int(p in (2, 3))
                on1 = m in ("fast", "tight", "always") or (
                    m in study.POLICIES and m != "never" and ((m == "reverse") == (p == 3)))
                arrive = on1 and not h1 and m not in ("single", "tight")
                on2 = arrive and (p != 4 or m in ("fast", "always"))
                if m in study.POLICIES:
                    positions.append(dict(case=i, method=m, prefix=0, task=0, processor=p, visit=p,
                                          winner=0, incumbent_s=10, lower_s=9, eft_s=eft, bin1=p,
                                          on1=int(on1), hit1=h1, bin2=p if arrive else -1,
                                          on2=int(on2), hit2=h2, numeric=0))
                checked += on1
                scanned += on2
                if m != "shadow":
                    envelope += on1 and h1
                    sub += on2 and h2
                    cut = (on1 and h1) or (on2 and h2)
            if not cut:
                trials.append(dict(case=i, method=m, task=0, processor=p,
                                   ready_s=eft - 1, start_s=eft - 1, eft_s=eft))
        kept = 6 - lower - envelope - sub
        for o, r in product(study.OUTPUTS, study.ROUTING):
            v = dict.fromkeys((*study.COUNTS, *study.PROFILE), 0)
            v.update(case=i, method=m, output=o, routing=r, feasible=6, evaluated=kept,
                     records=kept if o == "detail" else 0, lower=lower, capacity=envelope + sub,
                     subwindow=sub, envelopes=checked, windows=scanned, queries=checked + scanned,
                     tasks=1, makespan_s=10, status="ok", feature_ns=20 if o == "detail" else 10,
                     decision_ns=7, pressure_ns=int(m == "pressure"), check_ns=checked)
            audit.append(v)
    write(tmp_path, "audit", study.AUDIT, audit)
    write(tmp_path, "trials", TRIALS, trials)
    write(tmp_path, "positions", study.POSITIONS, positions)
    return cases, audit, trials, positions


def times(directory, cases, audit, damage=None):
    for p in (1, 2):
        clock = dict(process=p, seed=8506100+p, resolution_ns=1, clock_num=1, clock_den=10**9)
        pairs = study.PAIRS if p == 1 else study.PAIRS[::-1]
        rows = []
        for i in cases:
            for j, (a, b) in enumerate(pairs, 1):
                for n in range(1, 11):
                    rows.append(dict(case=i, process=p, pair=j, round=n, order="AB" if n % 2 else "BA",
                                     a=a, b=b, a_ns={"A": 15 if n % 2 else 5, "B": 6, "C": 100}[i],
                                     b_ns=10, a_trials=audit[i, a]["records"],
                                     b_trials=audit[i, b]["records"], status="ok"))
        if p == 1 and damage:
            damage(clock, rows)
        write(directory, f"clock{p}", CLOCK, [clock])
        write(directory, f"timings{p}", TIMING, rows)


def test_crossed_design():
    assert len(study.development()) == 176
    assert len(set(study.PAIRS)) == len(study.PAIRS) == 104
    assert all(("full", m) in study.CONTRASTS for m in study.POLICIES)
    assert all(a.split(".")[1:] == b.split(".")[1:] for a, b in study.PAIRS)
    assert {("tight", "single"), ("fast", "multi"), ("tight", "fast"), ("single", "multi"),
            ("pressure", "multi"), ("predict", "multi"), ("ordered", "shadow"),
            ("capacity", "multi"), ("full", "multi")} <= set(study.CONTRASTS)


def test_conditional_denominators_and_shadow(tmp_path, fixture):
    cases = fixture[0]
    times(tmp_path, cases, study.read_audit(tmp_path, cases))
    data = study.summarize(tmp_path, cases=cases)
    assert len(data["cases"]) == 3 * 104
    gates = {(r["method"], r["level"]): r for r in data["gates"] if r["group"] == "primary"}
    v = gates["multi", 2]
    assert (v["arrived"], v["enabled"], v["possible"], v["hits"], v["cuts"]) == (4, 2, 2, 2, 2)
    assert (v["miss_rate"], v["all_miss_rate"]) == (0, .5)
    assert gates["multi", 1]["false_rate"] == pytest.approx(2/3)
    assert gates["shadow", 2]["hits"] == 2 and gates["shadow", 2]["cuts"] == 0
    assert gates["never", 1]["false_rate"] is None
    assert gates["never", 2]["miss_rate"] is None and gates["never", 2]["all_miss_rate"] == 1
    assert ("single", 2) not in gates
    primary = next(r for r in data["groups"] if r["group"] == "primary")
    assert (primary["median_ratio"], primary["worst_case"], primary["order_flip"]) == (.8, "B", 1)
    assert next(r for r in data["groups"] if r["group"] == "C")["median_ratio"] == 10
    w = next(r for r in data["work"] if r["method"] == "multi" and r["group"] == "small")
    assert (w["n"], w["feature_ns"], w["decision_ns"]) == (2, 20, 14)


@pytest.mark.parametrize("field,value", [("seed", 8406101), ("order", "BA"), ("round", 3),
                                         ("a_trials", 3), ("b", "multi.light.cache"), ("b_ns", 0)])
def test_corrupt_pair(tmp_path, fixture, field, value):
    cases = fixture[0]
    def damage(clock, rows):
        (clock if field == "seed" else rows[0])[field] = value
    times(tmp_path, cases, study.read_audit(tmp_path, cases), damage)
    with pytest.raises(ValueError):
        study.summarize(tmp_path, cases=cases)


@pytest.mark.parametrize("change", [
    dict(evaluated=6), dict(subwindow=3), dict(pressure_ns=2), dict(decision_ns=-1),
    dict(feature_ns=-1), dict(check_ns=-1), dict(searches=1), dict(makespan_s=11), dict(status="failed"),
])
def test_bad_audit(tmp_path, fixture, change):
    cases, rows, _, _ = fixture
    next(r for r in rows if r["method"] == "multi").update(change)
    write(tmp_path, "audit", study.AUDIT, rows)
    with pytest.raises(ValueError):
        study.read_audit(tmp_path, cases)


@pytest.mark.parametrize("change", [
    dict(on1=0), dict(on2=0), dict(hit1=1), dict(hit2=0), dict(bin1=-1), dict(bin2=64),
    dict(bin2=-1), dict(numeric=1), dict(visit=3), dict(winner=1), dict(incumbent_s=11),
    dict(lower_s=10), dict(eft_s=10), dict(processor=1), dict(prefix=2),
])
def test_bad_gate(tmp_path, fixture, change):
    cases, _, _, rows = fixture
    audit = study.read_audit(tmp_path, cases)
    trials = study.retained(tmp_path, cases, audit)
    next(r for r in rows if r["method"] == "multi" and r["processor"] == 2).update(change)
    write(tmp_path, "positions", study.POSITIONS, rows)
    with pytest.raises(ValueError):
        study.position_counts(tmp_path, cases, trials, audit)


def test_all_methods_missing_same_negative(tmp_path, fixture):
    cases, _, _, rows = fixture
    audit = study.read_audit(tmp_path, cases)
    trials = study.retained(tmp_path, cases, audit)
    ref = {i: {(0, p): (0, p, 0, 10, 9, 11 if p != 4 else 10) for p in range(1, 5)} for i in cases}
    study.position_counts(tmp_path, cases, trials, audit, ref)
    write(tmp_path, "positions", study.POSITIONS, [r for r in rows if r["processor"] != 4])
    with pytest.raises(ValueError, match="incomplete fixed"):
        study.position_counts(tmp_path, cases, trials, audit, ref)


def test_frozen_gate_bits_and_random_sequence():
    from verify_step85 import verify_switches
    row = dict(case="A", prefix=0, visit=1, method="multi", bin1=0, bin2=0, on1=1, on2=0)
    model = {(1, 0): dict(benefit=1, predict=0), (2, 0): dict(benefit=0, predict=1)}
    verify_switches([row, dict(row, method="predict", on1=0, bin2=-1),
                     dict(row, method="reverse", on1=0, bin2=-1)], model)
    with pytest.raises(ValueError, match="changed decision"):
        verify_switches([dict(row, method="predict")], model)
    with pytest.raises(ValueError, match="out-of-order"):
        verify_switches([row, row], model)
    with pytest.raises(ValueError, match="changed decision"):
        verify_switches([dict(row, method="random", on1=2)], model)
