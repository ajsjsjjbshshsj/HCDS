import csv
import gzip
from collections import Counter
from itertools import product
from math import inf, nextafter

import pytest

import summarize_step84 as study
import verify_step84 as verify
from summarize_step82 import CLOCK, TIMING
from verify_step82 import TRIALS


def write(path, header, rows):
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "wt", encoding="ascii", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=header.split(","))
        writer.writeheader()
        writer.writerows(rows)


@pytest.fixture
def sample(tmp_path, monkeypatch):
    cases = {g: dict(family=g, tasks="1", processors="4", shape="fork", topology="rack", links="5")
             for g in "ABC"}
    monkeypatch.setattr(study, "development", lambda: cases)
    audit, trials, positions = [], [], []
    for i, m in product(cases, study.METHODS):
        lower = int(m not in ("full", "ordered"))
        sub = int(m in ("suffix", "limited", "fast", "propfast") and i != "B")
        evaluated = 4 - lower - sub
        for o, r in product(study.OUTPUTS, study.ROUTING):
            cache = int(r == "cache")
            row = dict.fromkeys(study.COUNTS, 0)
            row.update(case=i, method=m, output=o, routing=r, feasible=4, evaluated=evaluated,
                       records=evaluated if o == "detail" else 0, lower=lower, capacity=sub,
                       subwindow=sub, searches=3 - cache, hits=cache, tasks=1, trial_hops=3 - 3 * sub,
                       makespan_s=12, status="ok")
            if m in study.NEW:
                row.update(envelopes=1, windows=sub, queries=1 + sub, peak_bytes=30 if i == "A" else 40,
                           shared=1, propagations=int(m in ("prop", "propfast")))
            audit.append(row)
        # Synthetic trace. P3 establishes U, P2 then wins a tie by processor ID.
        for p, bound, eft in [(3, 10, 12), (2, 11, 12), (1, 11.5, 13), (0, 14, 14)]:
            cut = p == 1 and sub
            if not (cut or (p == 0 and lower)):
                trials.append(dict(case=i, method=m, task=0, processor=p, ready_s=eft - 2,
                                   start_s=eft - 2, eft_s=eft))
            if m not in study.NEW:
                continue
            pos = dict.fromkeys(verify.POSITIONS.split(","), "")
            pos.update(case=i, method=m, prefix=0, task=0, processor=p, visit=3-p, winner=2,
                       action="capacity" if cut else "lower" if not p else "evaluated",
                       checks="" if p == 3 else "LC" if p == 1 else "L",
                       incumbent_s="" if p == 3 else 12, lower_s=bound, eft_s=eft, indegree=3,
                       routes=3 if p == 1 else 0, hops=3 if p == 1 else 0, shared_links=int(p == 1),
                       deadlines="single" if p == 1 else "none", old_upstream=0, subwindow=int(cut))
            if cut:
                pos.update(proof_link=1, latest_start_s=10, window_start_s=7, window_end_s=10,
                           demand_s=4, available_s=3, members="1:0|2:0")
            positions.append(pos)
    write(tmp_path / "audit.csv", study.AUDIT, audit)
    write(tmp_path / "trials.csv.gz", TRIALS, trials)
    write(tmp_path / "positions.csv.gz", verify.POSITIONS, positions)
    return cases, audit, trials, positions


def times(directory, cases, audit, edit=None):
    for p in (1, 2):
        clock = dict(process=p, seed=8406100+p, resolution_ns=1, clock_num=1, clock_den=10**9)
        pairs = study.PAIRS if p == 1 else study.PAIRS[::-1]
        rows = []
        for i in cases:
            for j, (a, b) in enumerate(pairs, 1):
                for r in range(1, 11):
                    rows.append(dict(case=i, process=p, pair=j, round=r, order="AB" if r % 2 else "BA",
                                     a=a, b=b, a_ns={"A": 20 if r % 2 else 5, "B": 6, "C": 100}[i],
                                     b_ns=10, a_trials=audit[i, a]["records"],
                                     b_trials=audit[i, b]["records"], status="ok"))
        if edit and p == 1:
            edit(clock, rows)
        write(directory / f"clock{p}.csv", CLOCK, [clock])
        write(directory / f"timings{p}.csv", TIMING, rows)


def test_pair_design():
    assert len(study.development()) == 176
    assert len(set(study.PAIRS)) == len(study.PAIRS) == 80
    assert all(a.split(".")[1:] == b.split(".")[1:] for a, b in study.PAIRS)
    assert all(("full", m) in study.CONTRASTS for m in study.NEW)
    assert {("capacity", "fast"), ("slot", "fast"), ("tight", "fast"),
            ("tight", "prop"), ("fast", "propfast"), ("prop", "propfast")} <= set(study.CONTRASTS)


def test_gain_offsets_are_not_hidden_by_equal_counts():
    trials = {("x", "full"): dict.fromkeys(range(5)), ("x", "a"): dict.fromkeys([0, 1, 3]),
              ("x", "b"): dict.fromkeys([0, 2, 3])}
    row = study.gains("A", ["x"], "a", "b", trials)
    assert row["added"] == row["lost"] == row["added_cases"] == row["lost_cases"] == 1
    assert row["net"] == 0 and row["common"] == 2


def test_interaction_requires_both_mechanisms():
    trials = {("x", "tight"): dict.fromkeys(range(5)), ("x", "prop"): dict.fromkeys([1, 2, 3, 4]),
              ("x", "fast"): dict.fromkeys([0, 2, 3, 4]), ("x", "propfast"): {4: None}}
    result = verify.interactions({"x": dict(family="A")}, trials)
    assert result["primary"] == result["A"] == dict(eligible=3, added=2, cases=1)


def test_positions_and_summary(tmp_path, sample):
    cases = sample[0]
    audit = study.read_audit(tmp_path, cases)
    totals = verify.verify_positions(tmp_path, cases, audit)
    assert totals["ties"] == 18 and totals["subwindow"] == 8
    times(tmp_path, cases, audit)
    rows = study.summarize(tmp_path)
    assert len(rows["cases"]) == 240 and len(rows["work"]) == 88
    group = next(r for r in rows["groups"] if r["group"] == "primary")
    assert (group["median_ratio"], group["order_flip"]) == (0.925, 1)
    gain = next(r for r in rows["gains"] if (r["group"], r["a"], r["b"]) == ("primary", "slot", "fast"))
    assert (gain["kept_a"], gain["kept_b"], gain["added"], gain["added_cases"]) == (6, 5, 1, 1)
    w = next(r for r in rows["work"] if r["group"] == "primary" and r["method"] == "fast")
    assert (w["peak_bytes"], w["windows"], w["queries"]) == (40, 1, 3)


@pytest.mark.parametrize("field,value", [("order", "BA"), ("round", 4), ("seed", 8306101),
                                         ("a_trials", 3), ("b", "fast.light.cache"), ("a_ns", 0)])
def test_bad_timing(tmp_path, sample, field, value):
    def edit(clock, rows):
        (clock if field == "seed" else rows[0])[field] = value
    times(tmp_path, sample[0], study.read_audit(tmp_path, sample[0]), edit)
    with pytest.raises(ValueError):
        study.summarize(tmp_path)


@pytest.mark.parametrize("change", [
    dict(queries=0), dict(windows=0), dict(subwindow=2), dict(delayed=1), dict(multiple=2),
    dict(makespan_s=9), dict(evaluated=3), dict(records=4), dict(searches=5), dict(hits=1),
    dict(trial_hops=-1), dict(status="failed"),
])
def test_bad_accounting(tmp_path, sample, change):
    cases, rows, _, _ = sample
    next(r for r in rows if r["method"] == "fast").update(change)
    write(tmp_path / "audit.csv", study.AUDIT, rows)
    with pytest.raises(ValueError):
        study.read_audit(tmp_path, cases)


@pytest.mark.parametrize("change", [
    dict(incumbent_s=13), dict(winner=3), dict(visit=0), dict(lower_s=10),
    dict(demand_s=3), dict(window_end_s=11), dict(window_start_s=10), dict(proof_link=5),
    dict(members="1:0|1:1"), dict(members="3:0"), dict(members=""), dict(checks="L"),
    dict(old_upstream=1), dict(subwindow=0), dict(eft_s=12), dict(action="evaluated"),
])
def test_bad_position(tmp_path, sample, change):
    cases, _, _, positions = sample
    row = next(r for r in positions if r["method"] == "fast" and r["action"] == "capacity")
    row.update(change)
    write(tmp_path / "positions.csv.gz", verify.POSITIONS, positions)
    with pytest.raises(ValueError):
        verify.verify_positions(tmp_path, cases, study.read_audit(tmp_path, cases))


def test_neighbor_bound_and_strict_loss(sample):
    row = {field: str(value) for field, value in sample[-1][3].items()}
    row["lower_s"] = nextafter(12, inf)
    with pytest.raises(ValueError):
        verify.check_position(row, 12, 5, Counter())
    row["action"] = "numeric"
    verify.check_position(row, 12, 5, Counter())


def test_marginal_cost_uses_paired_case_medians():
    cases = {i: dict(family=i) for i in "ABC"}
    trials = {(i, "tight"): {0: (), 1: ()} for i in cases}
    trials.update({(i, "fast"): {0: ()} for i in cases})
    trials["B", "fast"][1] = ()
    samples = [dict(case=i, a="tight.light.cold", b="fast.light.cold", status="ok",
                    ratio=ratio, delta_ns=delta) for i, ratio, delta in
               [("A", 2, 40), ("B", .9, -70), ("C", 3, 200)]]
    costs = {x["group"]: x for x in verify.marginal_cost(cases, trials, samples)}
    assert costs["primary"]["n"] == 2 and costs["primary"]["ns_per_added"] == 30
    assert costs["added"]["faster"] == 1 and costs["added"]["ns_per_added"] == -40
    assert costs["no_added"]["ns_per_added"] is None
    # Reverse losses invalidate a simple cost per additional exclusion.
    trials["B", "fast"][2] = ()
    costs = {x["group"]: x for x in verify.marginal_cost(cases, trials, samples)}
    assert costs["primary"]["lost"] == 1 and costs["primary"]["ns_per_added"] is None


def test_incremental_witness_binding_and_roundtrip(tmp_path):
    row = dict.fromkeys(verify.POSITIONS.split(","), "")
    row.update(case="graph", method="fast", task="1", processor="0", subwindow="1",
               members="0:0|1:0")
    trials = {("graph", m): {} for m in study.METHODS}
    with pytest.raises(ValueError, match="envelope"):
        verify.collect_witnesses([row], "graph", trials, [])
    trials["graph", "tight"][1, 0] = ()
    out = []
    verify.collect_witnesses([row], "graph", trials, out)
    assert len(out) == 1 and out[0]["kept_tight"] and not out[0]["kept_fast"]
    path = tmp_path / "evidence.csv"
    verify.check_table(path, out, True)
    verify.check_table(path, out, False)
    out[0]["members"] = "1:0"
    with pytest.raises(ValueError, match="changed"):
        verify.check_table(path, out, False)
