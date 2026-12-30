from collections import Counter

import pytest

from verify_step82 import check_task, count_position


def visit(p, n, lower, finish, u="", action="evaluated", winner=0):
    return dict(task=1, processor=p, visit=str(n), lower_s=str(lower), eft_s=str(finish),
                incumbent_s=str(u), action=action, winner=winner,
                hops="3", routes="2", shared_links="1", checks="LCS")


def test_late_tie_and_opportunity_are_separate():
    full = {(1, 0): (1, 1, 5), (1, 1): (1, 1, 5), (1, 2): (2, 2, 6)}
    rows = [visit(1, 0, 2, 5), visit(0, 1, 3, 5, 5), visit(2, 2, 4, 6, 5)]
    assert check_task(rows, full, full, 3) == 1
    totals = Counter()
    for r in rows:
        count_position(totals, r)
    assert totals["ties"] == totals["strict_kept"] == totals["window_opportunities"] == 1
    assert totals["strict_kept_hops"] == 3
    assert totals["kept_hops"] == 9
    for action in ("numeric", "zero", "memory", "unreachable"):
        count_position(totals, dict(rows[2], action=action))
    assert totals["window_opportunities"] == 1
    assert totals["positions"] == 7 and totals["feasible"] == 5


@pytest.mark.parametrize("change", [
    {"incumbent_s": "7"}, {"action": "slot"}, {"winner": 1},
    {"visit": "2"}, {"processor": 1}, {"lower_s": "9"}, {"eft_s": "8"},
])
def test_reject_inconsistent_archive(change):
    full = {(1, 0): (1, 1, 5), (1, 1): (1, 1, 5)}
    rows = [visit(1, 0, 2, 5), dict(visit(0, 1, 3, 5, 5), **change)]
    with pytest.raises(ValueError):
        check_task(rows, full, full, 2)


def test_rejected_capacity_proof_and_retained_trial():
    full = {(1, 0): (1, 1, 5), (1, 1): (1, 2, 6)}
    retained = {(1, 0): full[1, 0]}
    rows = [visit(0, 0, 2, 5), dict(visit(1, 1, 3, 6, 5, "capacity"),
                                    demand_s="3", available_s="2")]
    assert check_task(rows, full, retained, 2) == 1
    rows[1]["available_s"] = "3"
    with pytest.raises(ValueError, match="window"):
        check_task(rows, full, retained, 2)
    with pytest.raises(ValueError, match="unsafe"):
        check_task(rows, full, full, 2)
