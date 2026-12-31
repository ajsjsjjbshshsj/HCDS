"""Small constructed examples for the manuscript's data extraction."""
import gzip

import pytest

from paper88_data import FAMILIES, check_builds, export, group_cases, limits


def test_small_bounds_inclusive_adjusted_lower_strict():
    small = dict(missing="0", median_ratio=str(1 / 1.05), worst_ratio=str(1 / 1.20))
    row = dict(missing="0", confirmatory="1", adjusted_low="1.00001")
    assert limits(row, small)["passes"] == 1
    assert limits(dict(row, adjusted_low="1"), small)["passes"] == 0
    assert limits(row, dict(small, median_ratio="0.95"))["passes"] == 0
    assert limits(row, dict(small, worst_ratio="0.83"))["passes"] == 0
    assert limits(dict(row, confirmatory="0", adjusted_low=""), small)["passes"] == ""
    with pytest.raises(ValueError, match="incomplete"):
        limits(row, dict(small, missing="1"))


def test_nested_target_counted_once():
    inputs = {
        "A": dict(group="A", primary="1", degree="16", topology="last", family="join"),
        "B": dict(group="B", primary="0", family="small"),
        "C": dict(group="C", primary="0", family="join", tasks="500"),
        "D": dict(group="public_montage_D", primary="0", family="public"),
        "E": dict(group="public_seismology_E", primary="0", family="public"),
    }
    groups = group_cases(inputs)
    assert groups["target"] == groups["primary"] == ["A"]
    assert sum(len(groups[g]) for g in FAMILIES) == 6
    assert groups["all"] == list("ABCDE")


def test_cross_build_compares_plans_and_counts_but_not_host_costs(tmp_path):
    left, right = tmp_path / "left", tmp_path / "right"
    for i, d in enumerate((left, right)):
        d.mkdir()
        for name in ("dag.txt", "positions.csv", "positions_controls.csv",
                     "positions_slot.csv", "replay.txt"):
            (d / (name + ".gz")).write_bytes(gzip.compress(b"identical", mtime=i))
        for name in ("inputs", "audit", "controls", "work", "gains", "gates", "opportunities"):
            export(d / (name + ".csv"), [dict(check_ns=i, peak_bytes=40*i, count=1)], False)
    check_builds(left, right)
    (right / "replay.txt.gz").write_bytes(gzip.compress(b"different"))
    with pytest.raises(ValueError, match="replay"):
        check_builds(left, right)
    (right / "replay.txt.gz").write_bytes(gzip.compress(b"identical"))
    export(right / "opportunities.csv", [dict(check_ns=1, count=2)], False)
    with pytest.raises(ValueError, match="opportunities"):
        check_builds(left, right)


def test_check_never_repairs_stale_data(tmp_path):
    path = tmp_path / "table.csv"
    export(path, [dict(added=1)], False)
    with pytest.raises(ValueError, match="stale"):
        export(path, [dict(added=2)], True)
    export(path, [dict(added=1)], True)
