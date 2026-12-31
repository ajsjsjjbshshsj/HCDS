"""Hand-calculated toy data for the independent interval checker."""
import csv
import gzip

import pytest

from independent87 import _aggregate, _estimate, _strata, verify_intervals


def _write(path, rows):
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "wt", encoding="ascii", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def _toy(directory, error=None):
    # Same four observations for each contrast. Worst relative and absolute cases differ.
    values = [("a", "left", 1, 2), ("b", "left", 150, 200),
              ("c", "right", 100, 100), ("d", "right", 110, 100)]
    _write(directory / "inputs.csv", [
        dict(case=name, group=base, family="join", primary=1, degree=16, topology="last")
        for name, base, _, _ in values])
    cases, groups, clocks = [], [], {1: [], 2: []}
    for tag, left, right in (("primary", "tight", "fast"), ("primary", "capacity", "multi"),
                             ("target", "lower", "fast"), ("target", "lower", "multi")):
        a, b = left + ".light.cache", right + ".light.cache"
        for name, base, x, y in values:
            for p in clocks:
                for t in range(1, 11):
                    clocks[p].append(dict(case=name, process=p, round=t, order="AB" if t <= 5 else "BA",
                                          a=a, b=b, a_ns=x, b_ns=y, a_trials=0, b_trials=0, status="ok"))
            cases.append(dict(case=name, base=base, a=a, b=b, a_records=0, b_records=0,
                              status="ok", below_resolution=0, ratio=x/y, delta_ns=x-y,
                              ab=x/y, ba=x/y, order_delta=0, p1=x/y, p2=x/y, process_delta=0,
                              a_ns=x, b_ns=y))
        for name in ("primary", "target"):
            # Only three possible resampled medians, 0.625, 0.875 and 1.05.
            groups.append(dict(group=name, a=a, b=b, n=4, n_bases=2, missing=0, below_resolution=0,
                               better=1, equal=1, worse=2, worst_case="a", worst_ratio=.5,
                               worst_delta_ns=-1, worst_loss_case="b", worst_loss_ns=50,
                               median_a_ns=105, median_b_ns=100, median_ratio=.875,
                               median_delta_ns=-.5, median_ab=.875, median_ba=.875,
                               median_p1=.875, median_p2=.875, confirmatory=int(tag == name),
                               ci_low=.625, ci_high=1.05, adjusted_low=.625 if name == tag else None,
                               adjusted_high=1.05 if name == tag else None))
    if error == "ratio":
        cases[0][error] = 9
    elif error == "order":
        clocks[1][0][error] = "BA"
    elif error:
        groups[0][error] = 4
    _write(directory / "cases.csv", cases)
    _write(directory / "groups.csv", groups)
    for p in clocks:
        _write(directory / f"timings{p}.csv.gz", clocks[p])


def test_hand_calculated_clusters(tmp_path):
    _toy(tmp_path)
    verify_intervals(tmp_path)


@pytest.mark.parametrize("error", ["order", "ratio", "better", "worst_case", "worst_loss_case",
                                   "ci_high", "adjusted_low"])
def test_reject_corrupted_reports_or_clocks(tmp_path, error):
    _toy(tmp_path, error)
    with pytest.raises(ValueError, match="AB/BA" if error == "order" else error):
        verify_intervals(tmp_path)


def test_endpoint_estimator_and_censored_cluster():
    cells = [(10, 200), (40, 20), (120, 10), (140, 300)]
    data = {(p, turn): (*cells[2*(p-1) + (turn > 5)], "AB" if turn <= 5 else "BA", "ok")
            for p in (1, 2) for turn in range(1, 11)}
    row = _estimate(data, "first")
    assert (row["ratio"], row["delta_ns"]) == (8/11, -30)
    data[1, 1] = (0, 200, "AB", "below_resolution")
    rows = [dict(row, case="a"), dict(row, case="b", base="second"),
            dict(_estimate(data, "third"), case="c")]
    group = _aggregate(rows, ("primary", "tight.light.cache", "fast.light.cache"))
    assert group["missing"] == group["below_resolution"] == 1
    assert group["ci_low"] is group["adjusted_high"] is None
    assert group["worst_case"] == group["worst_loss_case"] == "a"


def test_target_membership_is_fixed_by_inputs():
    def info(k, net):
        return dict(degree=k, topology=net, primary="1", family="join")

    cases = {("x",): info(8, "last"), ("y",): info(16, "direct"), ("z",): info(32, "middle")}
    assert _strata(cases) == {"primary": ["x", "y", "z"], "target": ["z"]}
