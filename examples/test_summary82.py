import csv
import gzip

import pytest

import summarize_step82 as study


def write(path, header, rows):
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "wt", newline="", encoding="ascii") as handle:
        writer = csv.writer(handle)
        writer.writerow(header.split(","))
        writer.writerows(rows)


def sample_run(directory, cases, edit=None):
    audit = []
    records = {}
    for i in cases:
        for m, o, route in study.VARIANTS:
            level = study.METHODS.index(m)
            cuts = [int(level >= j) for j in (2, 3, 4)]
            tried = 6 - sum(cuts)
            count = tried if o == "detail" else 0
            audit.append([i, m, o, route, 6, tried, count, *cuts, 0, 0, 2, 1, 2, 4.5, "ok"])
            records[i, f"{m}.{o}.{route}"] = count
    for process in (1, 2):
        write(directory / f"clock{process}.csv", study.CLOCK, [[process, 8206100 + process, 1, 1, 10**9]])
        rows = []
        endpoints = study.PAIRS if process == 1 else list(reversed(study.PAIRS))
        for i in cases:
            for j, (a, b) in enumerate(endpoints, 1):
                for k in range(1, 11):
                    order = "AB" if k % 2 else "BA"
                    x, y = (20, 10) if order == "AB" else (1, 4)
                    if cases[i]["family"] == "C":
                        x = 100
                    rows.append([i, process, j, k, order, a, b, x, y,
                                 records[i, a], records[i, b], "ok"])
        if process == 1 and edit:
            edit(audit, rows)
        name = "timings1.csv.gz" if process == 1 else "timings2.csv"
        write(directory / name, study.TIMING, rows)
    write(directory / "audit.csv", study.AUDIT, audit)


@pytest.fixture
def cases(monkeypatch):
    data = {f"example_{g}": dict(family=g, tasks="2", processors="3", shape="fork", topology="direct")
            for g in ("A", "C")}
    monkeypatch.setattr(study, "development", lambda: data)
    return data


def test_development_only():
    cases = study.development()
    assert len(cases) == 176
    assert {r["seed"] for r in cases.values()} == {"6100", "6101"}
    assert len(set(study.PAIRS)) == 60
    assert ("slot.detail.cold", "slot.light.cold") in study.PAIRS
    assert ("full.light.cold", "full.light.cache") in study.PAIRS


def test_ratio_before_aggregation_and_orientation(tmp_path, cases):
    sample_run(tmp_path, cases)
    result = study.summarize(tmp_path)
    assert len(result["cases"]) == 120
    a = result["cases"][0]
    assert (a["ratio"], a["delta_ns"]) == (1.125, 3.5)
    assert a["ab"] == 2 and a["ba"] == 0.25 and a["order_delta"] == 1.75
    assert a["p1"] == a["p2"] == 1.125
    primary = [r for r in result["groups"] if r["group"] == "primary"]
    assert len(primary) == 60
    assert all(r["n"] == r["better"] == r["order_flip"] == 1 for r in primary)
    assert all(r["process_flip"] == 0 and r["worst_case"] == "example_A" for r in primary)
    assert [r["selected"] for r in result["winner"]] == [1, 0, 0, 0]
    assert all(r["median_ratio"] == 1.125 for r in result["winner"])


def test_resolution_excludes_the_whole_contrast(tmp_path, cases):
    def censor(audit, rows):
        rows[0][7] = 0
        rows[0][-1] = "below_resolution"

    sample_run(tmp_path, cases, censor)
    result = study.summarize(tmp_path)
    first = result["cases"][0]
    assert first["ratio"] is None and first["below_resolution"] == 1
    group = next(r for r in result["groups"] if r["group"] == "primary")
    assert group["n"] == 0 and group["missing"] == 1 and group["median_ratio"] is None
    assert sum(r["status"] == "ok" for r in result["cases"]) == 119
    assert not any(r["selected"] for r in result["winner"])


@pytest.mark.parametrize("table,field,value", [
    ("timing", "drop", None), ("timing", "repeat", None),
    ("timing", "case", "foreign_holdout"), ("timing", "process", 2),
    ("timing", "pair", 2), ("timing", "order", "BA"),
    ("timing", "a_ns", 0), ("timing", "a_trials", 6), ("timing", "status", "failed"),
    ("timing", "status", "below_resolution"),
    ("audit", "drop", None), ("audit", "records", 6),
    ("audit", "makespan_s", 4.75), ("audit", "status", "failed"),
])
def test_reject_corruption(tmp_path, cases, table, field, value):
    def change(audit, rows):
        data, header = (audit, study.AUDIT) if table == "audit" else (rows, study.TIMING)
        if field == "drop":
            data.pop()
        elif field == "repeat":
            data.append(data[0])
        else:
            data[0][header.split(",").index(field)] = value

    sample_run(tmp_path, cases, change)
    with pytest.raises(ValueError):
        study.summarize(tmp_path)


@pytest.mark.parametrize("resolution,seed", [(0, 8206101), (2, 8206101), (1, 8206102)])
def test_clock_and_seed_match_run(tmp_path, cases, resolution, seed):
    sample_run(tmp_path, cases)
    write(tmp_path / "clock1.csv", study.CLOCK, [[1, seed, resolution, 1, 10**9]])
    with pytest.raises(ValueError):
        study.summarize(tmp_path)


def test_order_and_process_disagreement():
    samples = [
        dict(case="one", status="ok", below_resolution=0, ratio=2, ab=1, ba=3,
             order_delta=-2, p1=0.5, p2=3.5, process_delta=-3, delta_ns=12),
        dict(case="two", status="ok", below_resolution=0, ratio=0.5, ab=0.25, ba=0.75,
             order_delta=-0.5, p1=0.5, p2=0.5, process_delta=0, delta_ns=-30),
    ]
    row = study.per_group("primary", "a", "b", samples)
    assert (row["ratio_q1"], row["median_ratio"], row["ratio_q3"]) == (0.875, 1.25, 1.625)
    assert (row["better"], row["equal"], row["worse"]) == (1, 0, 1)
    assert row["worst_case"] == "two" and row["worst_delta_ns"] == -30
    assert row["order_flip"] == 0 and row["process_flip"] == 1
