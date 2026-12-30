from pathlib import Path

import pytest

from summarize_step51 import load, summarize, validate


def test_all_development_inputs():
    data = load(Path(__file__).parent / "step51")
    matrix = validate(data)
    assert sum(matrix.values()) == 13
    assert matrix["better", "worse"] == 1
    summary = summarize(data, "full", "joint")
    assert (summary["cases"], summary["better"], summary["equal"], summary["worse"]) == (129, 6, 122, 1)
    assert summary["worst_case"] == "suffix"
    assert summary["worst_loss_s"] == 2
    assert summary["median_delta_s"] == 0


def test_reject_different_budgets():
    data = load(Path(__file__).parent / "step51")
    data["runs"]["three_w24", "x_only"]["projections"] = "1"
    with pytest.raises(ValueError, match="budget"):
        validate(data)


def test_reject_missing_run():
    data = load(Path(__file__).parent / "step51")
    del data["runs"]["shared_t2_b1", "full"]
    with pytest.raises(ValueError, match="unpaired"):
        validate(data)
