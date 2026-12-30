from pathlib import Path

import pytest

from summarize_step52 import load, summarize, validate


@pytest.fixture
def data():
    return load(Path(__file__).with_name("step52"))


def test_reference_records(data):
    validate(data)
    cases = data[0]
    assert len(cases) == 229
    ids = [i for i, c in cases.items() if c["group"] == "layered"]
    assert len(ids) == 96
    result = summarize(data, ids, "slot")
    assert (result["feasible"], result["trials"]) == (64512, 20882)
    assert (result["lower"], result["capacity"], result["slot"]) == (33774, 9775, 81)
    assert result["faster"] + result["equal"] + result["slower"] == result["valid"]
    assert float(cases["shared_t5_b2"]["ccr"]) == pytest.approx(27 / 29)


def test_gcc_pairs():
    data = load(Path(__file__).with_name("step52"), "timings_gcc")
    validate(data)
    result = summarize(data, data[0], "slot", "capacity")
    assert result["valid"] + result["missing"] == 229


def test_reject_partial_or_corrupt_results(data):
    _, counts, timings = data
    key = "gap", "slot"
    counts[key]["slot"] = "0"
    with pytest.raises(ValueError, match="accounting"):
        validate(data)
    counts[key]["slot"] = "1"
    margin = counts[key]["min_loss_s"]
    counts[key]["min_loss_s"] = "0"
    with pytest.raises(ValueError, match="strict margin"):
        validate(data)
    counts[key]["min_loss_s"] = margin
    timings[key]["median_ns"] = "-1"
    with pytest.raises(ValueError, match="median"):
        validate(data)
    del timings[key]
    with pytest.raises(ValueError, match="unpaired"):
        validate(data)


def test_pair_before_aggregation_and_exclude_zero(data):
    ids = ["gap", "multihop", "late_tie", "capacity"]
    for i, full, slot in zip(ids, [10, 30, 25, 99], [5, 100, 10, 0]):
        data[2][i, "full"]["median_ns"] = full
        data[2][i, "slot"]["median_ns"] = slot
    result = summarize(data, ids, "slot")
    assert result["speedup"] == 2
    assert result["worst_case"] == "multihop"
    assert result["missing"] == 1
