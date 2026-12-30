import pytest

import csv
import io

from summarize_step6 import ROOT, aggregate, load, verify, pair_stats, paired_timing


def test_paired_not_ratio_of_medians():
    data = [("a", 10, 5), ("b", 30, 100), ("c", 25, 10), ("d", 16, 0)]
    result = pair_stats(data)
    assert result["median_ratio"] == 2
    assert result["missing"] == 1
    assert (result["better"], result["equal"], result["worse"]) == (2, 0, 1)
    assert result["worst_case"] == "b"
    assert result["worst_delta"] == -70
    assert pair_stats([])["median_ratio"] is None


def test_strata_and_negative_cases():
    data = load()
    verify(data)
    summary = aggregate(data)
    by_method = {(r["group"], r["mode"]): r for r in summary["quality"]}
    assert by_method["primary", "joint"]["n"] == 800
    assert by_method["A", "joint"]["n"] == 480
    assert by_method["B", "joint"]["n"] == 320
    assert by_method["C", "joint"]["n"] == 80
    for platform in ("msvc", "gcc"):
        row = paired_timing(data, list(data["cases"]), platform, "full", "slot")
        assert row["n"] + row["missing"] == 880
        assert row["trials"] <= row["feasible"]
    key = next(iter(data["runs"]))
    data["runs"].pop(key)
    with pytest.raises(ValueError, match="unpaired"):
        verify(data)


def test_timing_and_cut_guards():
    data = load()
    t = next(iter(data["gcc"].values()))
    median = t["median_ns"]
    t["median_ns"] = "-1"
    with pytest.raises(ValueError, match="median"):
        verify(data)
    t["median_ns"] = median
    first = next(row for row in data["pruning"].values() if row["min_loss_s"])
    first["min_loss_s"] = "0"
    with pytest.raises(ValueError, match="margin"):
        verify(data)


@pytest.mark.parametrize("split,summary", [("dev", "dev-summary"), ("holdout", "summary")])
def test_rebuild_both_summaries(split, summary):
    data = load(ROOT / split, split)
    verify(data)
    rows = aggregate(data)
    for key, table in rows.items():
        buffer = io.StringIO()
        writer = csv.DictWriter(buffer, fieldnames=list(table[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(r for r in table if r["group"] in ("primary", "A", "B", "C"))
        assert (ROOT / summary / f"{key}.csv").read_text(encoding="ascii") == buffer.getvalue()


def test_local_and_prefix_checks():
    data = load(ROOT / "dev", "dev", local=True)
    verify(data)
    assert data["platforms"] == ("local",)
    first = next(iter(data["pairs"].values()))
    first["joint"] = str(1 - int(first["joint"]))
    with pytest.raises(ValueError, match="prefix decision"):
        verify(data)
