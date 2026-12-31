"""Toy observations only. No measured workflow is used to test Step 8.7 estimators."""
from copy import deepcopy
from random import Random
from statistics import median

import pytest

import statistics87 as stats


def source(group, k=16, topology="last", family="join", primary="1", tasks=100):
    return dict(group=group, degree=str(k), topology=topology, family=family,
                primary=primary, tasks=str(tasks))


def sample(case, a_ns=100, b_ns=100, a="tight", b="fast"):
    return [dict(case=case, process=str(p), round=str(t), order="AB" if t <= 5 else "BA",
                 a=f"{a}.light.cache", b=f"{b}.light.cache", a_ns=str(a_ns), b_ns=str(b_ns),
                 a_trials="0", b_trials="0", status="ok")
            for p in (1, 2) for t in range(1, 11)]


def test_frozen_loads_and_public_sources_are_distinct():
    inputs = {
        "x": source("same", topology="direct"),
        "y": source("same", topology="middle"),
        "z": source("low", k=8),
        "large": source("big", primary="0", tasks=500),
        "small": source("tiny", family="small", primary="0", tasks=24),
        "sky": source("public_montage_1", family="public", primary="0"),
        "earth": source("public_seismology_1", family="public", primary="0"),
    }
    assert stats.strata(inputs) == dict(primary=["x", "y", "z"], target=["y"], small=["small"],
                                        montage=["sky"], seismology=["earth"], large=["large"])
    inputs["alien"] = source("public_unknown", family="public", primary="0")
    with pytest.raises(ValueError, match="unregistered"):
        stats.strata(inputs)
    inputs["alien"] = source("same", family="small", primary="0")
    with pytest.raises(ValueError, match="base family"):
        stats.strata(inputs)


def test_ratio_and_difference_of_medians_are_not_medians_of_ratios_or_differences():
    measurements = sample("x")
    cells = [(10, 200), (40, 20), (120, 10), (140, 300)]
    for index, row in enumerate(measurements):
        row["a_ns"], row["b_ns"] = map(str, cells[index // 5])
    (case,), groups = stats.summarize({"x": source("one")}, measurements)
    assert (case["a_ns"], case["b_ns"], case["ratio"], case["delta_ns"]) == (80, 110, 8/11, -30)
    assert case["ratio"] != median(x/y for x, y in cells)
    assert case["delta_ns"] != median(x-y for x, y in cells)
    assert (case["ab"], case["ba"], case["p1"], case["p2"]) == (13/21, 9/16, 5/22, 26/31)
    assert all(g["n_bases"] == 1 and g["ci_low"] is None for g in groups)


def test_cluster_draws_keep_all_siblings_even_with_unequal_base_sizes():
    rows = [dict(base="a", ratio=1), dict(base="a", ratio=3), dict(base="b", ratio=9)]
    draws = {(0, 0): 1, (0, 1): 1, (1, 1): 1}
    # Replicate medians are 2, 3, 9. Taking one median per cluster would give 2, 5.5, 9.
    lo, hi, adj_lo, adj_hi = stats._intervals(rows, draws, True)
    assert (lo, hi) == pytest.approx((2.05, 8.7))
    assert (adj_lo, adj_hi) == pytest.approx((2.00625, 8.9625))
    assert stats._intervals(rows, draws, False) == (lo, hi, None, None)


def test_group_scope_ties_and_worst_by_relative_or_absolute_loss():
    inputs = {i: source("left" if i in "ab" else "right") for i in "dbca"}
    rows = sample("a", 1, 2) + sample("b", 150, 200) + sample("c") + sample("d", 110, 100)
    cases, (main, subset) = stats.summarize(inputs, rows)
    assert (main["n"], main["n_bases"], main["better"], main["equal"], main["worse"]) == (4, 2, 1, 1, 2)
    assert (main["worst_case"], main["worst_ratio"], main["worst_delta_ns"]) == ("a", .5, -1)
    assert (main["worst_loss_case"], main["worst_loss_ns"]) == ("b", 50)
    assert (main["ratio_q1"], main["median_ratio"], main["ratio_q3"]) == pytest.approx((.6875, .875, 1.025))
    assert main["ci_low"] == .625 and main["ci_high"] == 1.05
    assert main["confirmatory"] == 1 and main["adjusted_low"] == .625
    assert subset["confirmatory"] == 0 and subset["adjusted_low"] is None
    assert stats.summarize(inputs, list(reversed(rows))) == (cases, [main, subset])


def test_primary_intervals_match_explicit_cluster_resampling():
    values = [[2, 3], [4], [5, 6], [8], [9], [11, 12]]
    inputs, rows = {}, []
    for i, pair in enumerate(values):
        for j, v in enumerate(pair):
            key = f"{i}_{j}"
            inputs[key] = source(f"base_{i}", k=4)
            rows.extend(sample(key, v, 10, a="capacity", b="multi"))
    _, (main,) = stats.summarize(inputs, rows)
    rng = Random(8707001)
    observed = sorted(median(v/10 for _ in values for v in rng.choice(values)) for _ in range(20_000))
    for key, p in zip(("ci_low", "ci_high", "adjusted_low", "adjusted_high"),
                      (.025, .975, .003125, .996875)):
        x = p * 19_999
        k = int(x)
        assert main[key] == pytest.approx(observed[k] * (1 - (x-k)) + observed[k+1] * (x-k))


def test_below_resolution_has_no_claim_or_implicit_zero():
    inputs = {k: source(k) for k in "xyz"}
    rows = sample("x") + sample("y") + sample("z")
    rows[3].update(status="below_resolution", a_ns="0")
    cases, groups = stats.summarize(inputs, rows)
    assert cases[0]["ratio"] is None and cases[0]["status"] == "below_resolution"
    for g in groups:
        assert (g["missing"], g["below_resolution"], g["n"], g["n_bases"]) == (1, 1, 2, 2)
        assert g["ci_low"] is None and g["adjusted_high"] is None


@pytest.mark.parametrize("change", [dict(process="2"), dict(round="3"), dict(order="BA"),
                                    dict(a_ns="0"), dict(status="error"), dict(a_trials="1")])
def test_corrupt_measurement_rejected(change):
    rows = sample("x")
    rows[0].update(change)
    with pytest.raises(ValueError):
        stats.summarize({"x": source("a")}, rows)


def test_missing_or_unpaired_inputs_rejected():
    inputs = {"x": source("a"), "y": source("b")}
    rows = sample("x") + sample("y")
    with pytest.raises(ValueError, match="incomplete"):
        stats.summarize(inputs, rows[:-1])
    with pytest.raises(ValueError, match="incomplete"):
        stats.summarize(inputs, rows + sample("x", a="full"))
    for row in rows[:20]:
        if row["order"] == "AB":
            row["a_ns"] = "120"
        else:
            row["a_ns"] = "80"
    for row in rows[20:]:
        row["b_ns"] = "70" if row["process"] == "1" else "130"
    original = deepcopy(rows)
    _, groups = stats.summarize(inputs, rows)
    assert all(g["order_flip"] == g["process_flip"] == 1 for g in groups)
    assert all(g["worst_loss_case"] is None and g["worst_loss_ns"] == 0 for g in groups)
    assert rows == original
