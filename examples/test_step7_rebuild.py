"""Regression and fault-injection checks for the evidence handed to readers."""
import pytest

import rebuild_step7 as report


@pytest.fixture(scope="module")
def tables():
    return report.rebuild()


def test_delivery_is_reproducible_and_never_overwrites(tables, tmp_path):
    report.publish(tables)
    target = tmp_path / "new"
    report.publish(tables, target)
    for name in tables:
        assert report.read(name, target) == report.read(name, report.HERE / "step7")
    with pytest.raises(FileExistsError):
        report.publish(tables, target)


def test_pruning_reduces_trials_but_not_every_host_time(tables):
    rows = report.index(tables["pruning"], "group", "mode")
    assert [rows["primary", k]["trials"] for k in report.LEVELS] == [246848, 70675, 52355, 52232]
    assert [rows[g, "slot"]["new_cut_cases"] for g in "ABC"] == [43, 0, 0]
    times = report.index(tables["timing"], "group", "platform", "baseline", "mode")
    for platform, faster in (("gcc", 751), ("msvc", 780)):
        assert times["primary", platform, "full", "slot"]["better"] == faster
        assert times["C", platform, "full", "slot"]["worse"] == 80
        assert times["primary", platform, "capacity", "slot"]["worse"] > 0


def test_prefix_and_independent_replays(tables):
    rows = report.index(tables["prefixes"], "group")
    assert rows["primary",]["reversed_cases"] == 473
    assert rows["primary",]["comparable"] == 0
    assert rows["C",]["comparable"] == 61
    assert rows["C",]["better_worse"] == 4
    for base in ("full", "x_only"):
        row = report.index(tables["contrasts"], "group", "baseline", "mode")["C", base, "joint"]
        assert (row["better"], row["equal"], row["worse"], row["total_delta"]) == (8, 68, 4, -24.5)
    assert [r["q_s"] for r in tables["cases"]] == [106.25, 102] * 2
    assert [r["makespan_s"] for r in tables["cases"]] == [106.25, 102, 106.25, 126]


def test_prediction_errors_and_missing_suffix(tables):
    details = tables["interventions"]
    errors = [v for row in details for k, v in row.items() if k.endswith("_error_s")]
    assert len(details) == 61 and errors == [0] * 244
    moved = [r for r in details if r["moved"]]
    assert len(moved) == 12
    bare = [r for r in moved if not r["has_tail"]]
    assert len(bare) == 6 and all(r["joint_gain_s"] > 0 for r in bare)
    tail = [r for r in moved if r["has_tail"]]
    assert sum(r["joint_gain_s"] > 0 and r["tail_in_prefix"] for r in tail) == 2
    assert sum(r["tail_decisive_loss"] and not r["tail_in_prefix"] for r in tail) == 4
    assert sum(r["joint_gain_s"] for r in details) == -24.5


def test_negative_sample_invalid_even_if_median_unchanged(monkeypatch):
    row = dict(case="sample", mode="full", median_ns="3", t1_ns="-1", t2_ns="2",
               t3_ns="3", t4_ns="4", t5_ns="5")
    monkeypatch.setattr(report, "read", lambda name: [row])
    with pytest.raises(ValueError, match="negative sample"):
        report.timings("timings")


@pytest.mark.parametrize(("field", "value"), [
    ("keep_s", "999"), ("prefix", "invalid"), ("keep_slots", "invalid"),
    ("local_slots", "invalid"), ("rf", "0"), ("re", "0"), ("other", "0"),
    ("local_j", "1"), ("keep_x", "1"), ("local_end_j", "1"),
])
def test_interventions_reject_inconsistent_prefix_and_times(field, value):
    row = next(r for r in report.read("pairs") if r["case"] == report.PROBES[1])
    row[field] = value
    runs = report.index(report.read("runs"), "case", "mode")
    with pytest.raises(ValueError, match="intervention"):
        report.interventions({(row["case"],): row}, runs, report.read("events"))


@pytest.mark.parametrize(("file", "field", "problem"), [
    ("timings_gcc", "median_ns", "median"),
    ("pruning", "trials", "pruning"),
    ("controls", "eligibility", "counts"),
    ("pairs", "keep_q", "prefix"),
])
def test_inconsistent_records_fail(monkeypatch, file, field, problem):
    original = report.read

    def altered(name, root=report.RAW):
        rows = original(name, root)
        if name == file:
            rows[0][field] = f"{float(rows[0][field]) + 1:g}"
        return rows

    monkeypatch.setattr(report, "read", altered)
    with pytest.raises(ValueError, match=problem):
        report.rebuild()


@pytest.mark.parametrize(("kind", "task", "key"), [
    ("hop", "5", "ready"), ("hop", "6", "planned_start"),
    ("task", "7", "start"), ("task", "6", "resource"),
])
def test_shifted_intervals_or_changed_mapping_fail(kind, task, key):
    case = report.PROBES[1]
    events = [r for r in report.read("events") if r["case"] == case and r["mode"] == "full"]
    changed = next(r for r in events if r["type"] == kind and r["task"] == task)
    changed[key] = str(int(changed[key]) + 1)
    pair = next(r for r in report.read("pairs") if r["case"] == case)
    run = next(r for r in report.read("runs") if r["case"] == case and r["mode"] == "full")
    with pytest.raises(ValueError, match="timeline"):
        report.trace(case, "full", events, pair, run)
