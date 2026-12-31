"""Counterexample to reading an unpopulated 'missed' counter from the frozen pass."""
import pytest

from holdout_opportunities import count


def test_skipped_tight_and_second_stage_are_distinct():
    model = {(1,0):(0,False,False), (1,1):(4,False,True), (1,2):(36,True,True)}
    rows = [dict(bin=k,tight=t,fast=f,multi=m)
            for k,t,f,m in [(0,1,1,0),(1,1,1,0),(2,1,1,1),(1,0,1,0),(2,0,1,0)]]
    v = count(rows, model)
    assert v["missed"] == v["possible"]-v["hits"] == v["thin_missed"] == 2
    assert v["relax_missed"] == v["unseen_missed"] == 1
    assert v["before_gate"] == v["reached_missed"] == 1
    assert count([dict(bin=-1)], model)["missed"] == 0


def test_reject_cut_without_proof():
    with pytest.raises(ValueError,match="frozen action"):
        count([dict(bin=0,tight=0,fast=1,multi=1)], {(1,0):(36,True,True)})
