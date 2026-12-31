"""Boundary and leakage tests for the deterministic Step 8.5 gate export."""
from io import StringIO

import pytest

from calibrate_step85 import estimate, prefixes, render


def test_conditioned_cost_and_reach():
    # The very costly survivor is not a saved trial.
    assert estimate([(1, 30, 10, 20), (0, 0, 14, -10)]) == (2, 1, 30, 12, 3, 5)
    header = "case,task,processor,bin,hit1,hit2,numeric,round,batch,c0,c1,c2,t0,t1,t2\n"
    rows = [f"A_6100,1,2,7,1,0,0,{i},8,8,16,16,40,16,16\n" for i in range(6)]
    labels = {("A_6100", "1", "2"): (1, 0, 0)}
    _, data = prefixes(StringIO(header + "".join(rows)), labels)
    assert data == {("6100", 1, 7): [(1, 4.0, 1.0, 3.0)]}
    for bad in (rows[1:], rows + rows[:1], [s.replace(",1,0,0,", ",0,0,0,") for s in rows]):
        with pytest.raises(ValueError):
            prefixes(StringIO(header + "".join(bad)), labels)


def test_frozen_decision_masks_and_undercoverage():
    win = (1, 16, 1, 15)
    loss = (0, 0, 1, -1)
    data = {("6100", 1, 0): [win] * 31,                       # below support
            ("6100", 1, 1): [win] * 8 + [loss] * 24,         # P == 1/4
            ("6100", 1, 2): [win] * 2 + [loss] * 30,         # G == 0
            ("6100", 1, 3): [win] * 4 + [loss] * 28,         # positive G, P < 1/4
            ("6100", 2, 63): [(1, 1, 2, -1)] * 32}           # negative G, P == 1
    header, _ = render(data)
    assert "predicted_mask[] = {0x0000000000000002ULL, 0x8000000000000000ULL}" in header
    assert "benefit_mask[] = {0x000000000000000aULL, 0x0000000000000000ULL}" in header
    data["6101", 1, 0] = [win] * 100
    data["6101", 2, 63] = [loss] * 100
    assert render(data)[0] == header
