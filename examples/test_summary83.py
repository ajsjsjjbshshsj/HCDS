import csv
import gzip
from collections import Counter
from math import inf, nextafter

import pytest

import summarize_step83 as study
import verify_step83 as verify
from summarize_step82 import CLOCK, TIMING
from verify_step82 import TRIALS


def write(path, header, rows):
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "wt", encoding="ascii", newline="") as stream:
        w = csv.DictWriter(stream, fieldnames=header.split(","))
        w.writeheader()
        w.writerows(rows)


@pytest.fixture
def cases(monkeypatch):
    cases = {g: dict(family=g, tasks="4", processors="3", shape="fork", topology="rack")
             for g in "ABC"}
    monkeypatch.setattr(study, "development", lambda: cases)
    return cases


@pytest.fixture
def audit(cases):
    rows = []
    for i in cases:
        for m, o, r in study.VARIANTS:
            pre = int(m in ("pre", "both"))
            stop = int(m in ("stop", "both"))
            lower = 0 if m in ("full", "ordered") else 2 - pre
            capacity = int(m not in ("full", "ordered", "lower"))
            slot = int(m == "slot")
            evaluated = 10 - lower - capacity - slot - pre - stop
            cache = r == "cache"
            queries, hits = 12 - pre, 4 if cache else 0
            rows.append(dict(
                case=i, method=m, output=o, routing=r, feasible=10, evaluated=evaluated,
                records=evaluated if o == "detail" else 0, lower=lower, capacity=capacity,
                slot=slot, zero=0, numeric=0, pre=pre, stop=stop, unsafe=0, memory=1,
                unreachable=1, queries=queries, searches=queries - hits, hits=hits,
                entries=queries - hits if cache else 0,
                cache_build_ns=100 + int(o == "detail") if cache else 0,
                prepared_hops=0 if m == "full" else 20 - 2 * pre, trial_hops=2 * evaluated + stop,
                partial_hops=stop, tasks=4, reservations=2, hops=3, makespan_s=8.5, status="ok"))
    return rows


def sample(directory, cases, audit, edit=None):
    write(directory / "audit.csv", study.AUDIT, audit)
    records = {(r["case"], ".".join(r[k] for k in ("method", "output", "routing"))):
               r["records"] for r in audit}
    for p in (1, 2):
        clock = dict(process=p, seed=8306100 + p, resolution_ns=1, clock_num=1, clock_den=10**9)
        pairs = study.PAIRS if p == 1 else study.PAIRS[::-1]
        rows = []
        for i in cases:
            for j, (a, b) in enumerate(pairs, 1):
                for k in range(1, 11):
                    x = (40, 20)[p - 1] if k % 2 else (5, 1)[p - 1]
                    rows.append(dict(case=i, process=p, pair=j, round=k, order="AB" if k % 2 else "BA",
                                     a=a, b=b, a_ns={"A": x, "B": 6, "C": 100}[i], b_ns=10,
                                     a_trials=records[i, a], b_trials=records[i, b], status="ok"))
        if edit and p == 1:
            edit(clock, rows)
        write(directory / f"clock{p}.csv", CLOCK, [clock])
        write(directory / ("timings1.csv.gz" if p == 1 else "timings2.csv"), TIMING, rows)


def test_development_and_factorial_contrasts():
    cases = study.development()
    assert len(cases) == 176 and {r["seed"] for r in cases.values()} == {"6100", "6101"}
    assert len(set(study.PAIRS)) == len(study.PAIRS) == 68
    assert set(x for pair in study.PAIRS for x in pair) == {".".join(v) for v in study.VARIANTS}
    for a, b in (("basis", "pre"), ("basis", "stop"), ("pre", "both"), ("stop", "both"),
                 ("capacity", "basis"), ("capacity", "both"), ("full", "both"),
                 ("full", "basis"), ("full", "pre"), ("full", "stop")):
        for output in study.OUTPUTS:
            for route in study.ROUTING:
                assert (f"{a}.{output}.{route}", f"{b}.{output}.{route}") in study.PAIRS


def test_contrasts_keep_process_order_and_probe_separate(tmp_path, cases, audit):
    sample(tmp_path, cases, audit)
    result = study.summarize(tmp_path)
    assert set(result) == {"cases", "groups", "work"}
    assert len(result["cases"]) == 3 * 68
    a = result["cases"][0]
    assert (a["ratio"], a["delta_ns"], a["ab"], a["ba"], a["p1"], a["p2"]) == (
        1.25, 2.5, 3, 0.3, 2.25, 1.05)
    g = next(r for r in result["groups"] if r["group"] == "primary")
    assert (g["median_ratio"], g["worst_case"], g["order_flip"]) == (0.925, "B", 1)
    assert (g["better"], g["equal"], g["worse"]) == (1, 0, 1)
    work = {(r["group"], r["method"], r["routing"]): r for r in result["work"]}
    assert len(work) == 4 * 9 * 2
    w = work["primary", "both", "cache"]
    assert (w["evaluated"], w["pre"], w["stop"], w["searches"], w["hits"]) == (12, 2, 2, 14, 8)
    assert w["cache_build_ns"] == 200 and work["C", "both", "cache"]["cache_build_ns"] == 100


def test_censor_entire_case_contrast(tmp_path, cases, audit):
    def censor(clock, rows):
        rows[0].update(a_ns=0, status="below_resolution")
    sample(tmp_path, cases, audit, censor)
    result = study.summarize(tmp_path)
    groups = [r for r in result["groups"] if r["group"] == "primary"]
    assert sum(r["missing"] for r in groups) == 1
    assert groups[0]["median_ratio"] == 0.6 and result["cases"][0]["ratio"] is None


@pytest.mark.parametrize("field,value", [
    ("seed", 8206101), ("order", "BA"), ("round", 2), ("a_trials", 3),
    ("a_ns", 0), ("case", "holdout"), ("a", "slot.detail.cache"),
])
def test_reject_timing_corruption(tmp_path, cases, audit, field, value):
    def edit(clock, rows):
        (clock if field == "seed" else rows[0])[field] = value
    sample(tmp_path, cases, audit, edit)
    with pytest.raises(ValueError):
        study.summarize(tmp_path)


@pytest.mark.parametrize("edit", [
    dict(records=10), dict(memory=0), dict(stop=1, evaluated=9), dict(pre=1, evaluated=9),
    dict(queries=20), dict(hits=12, searches=0), dict(entries=2), dict(cache_build_ns=1),
    dict(prepared_hops=24), dict(makespan_s=10), dict(trial_hops=-1), dict(status="failed"),
    dict(unsafe=1), dict(partial_hops=1), dict(trial_hops=1),
])
def test_reject_audit_corruption(tmp_path, cases, audit, edit):
    audit[0].update(edit)
    write(tmp_path / "audit.csv", study.AUDIT, audit)
    with pytest.raises(ValueError):
        study.read_audit(tmp_path, cases)


@pytest.fixture
def visits():
    rows, full, kept = [], {}, {}
    for p, action, checks, upper, initial, lower, eft in [
            (6, "numeric", "", "", 0, 0, 12),
            (4, "evaluated", "L", 12, 3, 3, 10),
            (1, "evaluated", "L", 10, 4, 4, 10),
            (3, "stop", "LC", 10, 5, 8, 12),
            (2, "capacity", "LC", 10, 6, 9, 11),
            (5, "lower", "L", 10, 7, 11, 12),
            (8, "numeric", "L", 10, 8, nextafter(10, inf), 11),
            (0, "pre", "", 10, 12, 12, 15),
    ]:
        row = dict.fromkeys(verify.POSITIONS.split(","), "")
        row.update(method="both", task=0, processor=p, visit=len(rows), winner=1, action=action,
                   checks=checks, incumbent_s=upper, initial_s=initial, certified=str(int(p != 6)),
                   lower_s=lower, eft_s=eft, indegree=1, routes=1, hops=2, processed_hops=0,
                   partial_ready_s=0, partial_bound_s=0)
        if action == "stop":
            row.update(processed_hops=1, partial_ready_s=8, partial_bound_s=11)
        elif action == "capacity":
            row.update(proof_link=1, latest_start_s=9, window_start_s=4, window_end_s=9,
                       demand_s=4, available_s=3)
        elif action == "evaluated":
            row.update(routes=0, hops=0)
        rows.append(row)
        full[0, p] = (9, 9, eft)
        if p in (1, 4, 6, 8):
            kept[0, p] = full[0, p]
    rows.append(dict(task=0, processor=7, winner=1, action="memory", visit="", incumbent_s="", eft_s=""))
    return rows, full, kept, dict(processors=9, links=2)


def test_reconstruct_tie_fallback_partial_and_pre(visits):
    counts = Counter()
    assert verify.check_task(*visits, counts) == 0
    assert [counts[k] for k in verify.CUTS] == [1, 1, 1, 1]
    assert counts["ties"] == counts["unsafe"] == counts["memory"] == 1
    assert counts["numeric"] == 2 and counts["evaluated"] == 4
    assert (counts["queries"], counts["prepared_hops"], counts["trial_hops"]) == (5, 8, 5)


@pytest.mark.parametrize("index,change", [
    (0, dict(action="evaluated")), (1, dict(incumbent_s=10)), (2, dict(winner=4)),
    (3, dict(processed_hops=2)), (3, dict(partial_bound_s=nextafter(10, inf))),
    (4, dict(available_s=4)), (4, dict(initial_s=4)), (5, dict(visit=6)),
    (6, dict(action="lower")), (7, dict(certified="0")), (8, dict(visit=8)),
])
def test_reject_bad_prefix_witness(visits, index, change):
    visits[0][index].update(change)
    with pytest.raises(ValueError):
        verify.check_task(*visits, Counter())


def test_verify_position_files_match_counts_and_same_prefix(tmp_path):
    cases = {"x": dict(processors=1, tasks=1, links=0)}
    audit = {}
    for m in study.METHODS:
        audit["x", m + ".light.cold"] = Counter(tasks=1, feasible=1, evaluated=1)
        audit["x", m + ".detail.cold"] = dict(records=1)
    write(tmp_path / "trials.csv.gz", TRIALS, [
        dict(case="x", method=m, task=0, processor=0, ready_s=0, start_s=0, eft_s=2)
        for m in study.METHODS])
    rows = [dict(case="x", method=m, prefix=0, task=0, processor=0, visit=0, winner=0,
                 action="evaluated", initial_s=2, certified=1, lower_s=2, eft_s=2, indegree=0,
                 routes=0, hops=0, processed_hops=0, partial_ready_s=0, partial_bound_s=0)
            for m in study.NEW]
    path = tmp_path / "positions.csv.gz"
    write(path, verify.POSITIONS, rows)
    assert verify.verify_positions(tmp_path, cases, audit)["evaluated"] == 4
    rows[1]["initial_s"] = 1
    write(path, verify.POSITIONS, rows)
    with pytest.raises(ValueError, match="ablation changed prefix"):
        verify.verify_positions(tmp_path, cases, audit)


def test_reconstruct_changes_due_to_order():
    rows = [dict(visit="0", certified="1", task="0", processor=0, action="evaluated",
                 incumbent_s="", lower_s=12, eft_s=12, winner=1, hops=3),
            dict(visit="1", certified="1", task="0", processor=1, action="evaluated",
                 incumbent_s=12, lower_s=4, eft_s=4, winner=1, hops=0)]
    counts = Counter()
    verify.compare_orders(rows, {(0, 1)}, counts)
    assert counts["first_changed"] == counts["added"] == 1 and counts["added_hops"] == 3
    with pytest.raises(ValueError, match="missing capacity lower cut"):
        verify.compare_orders(rows, {(0, 0), (0, 1)}, Counter())
    with pytest.raises(ValueError, match="removed a winner"):
        verify.compare_orders(rows, set(), Counter())
    rows[0]["certified"] = "0"
    verify.compare_orders(rows, set(), counts)
    assert counts["uncertified_prefixes"] == 1
