"""Frozen design checks and small negative controls. No schedules or timings are rerun."""
import math
from collections import Counter, deque
from statistics import geometric_mean

import pytest

from chains89 import chain
from report89 import estimate, quantile, layers, interventions
from sources import read, history, rebuild
from study89 import verify_lock, CAT
from verify89 import (DATA, HERE, METHODS, TIMED, decision, records, verify_times,
                      validate_trace)


def test_frozen_structure_and_splits():
    verify_lock()
    rows=read(CAT)
    assert len(rows)==len({r["input_sha256"] for r in rows})==540
    assert len({r["group"] for r in rows})==111
    assert len({r["shape_sha256"] for r in rows})==135
    assert history().isdisjoint({r["shape_sha256"] for r in rows})
    assert Counter(r["family"] for r in rows)==dict(slot=192,general=160,sync=128,public=60)
    sub=layers({r["case"]:r for r in rows})
    assert len(sub["public_base"])==len(sub["public_high"])==30
    sources=rebuild()
    assert len({r["family"] for r in sources})==5 and len(sources)==15


def test_balanced_clock_exception():
    rows=[dict(case="a",a=a,b=b,phase=p,round=str(i),order=("AB","BA")[i%2],
               a_ns="10",b_ns="11") for a,b in TIMED for p in ("1","2") for i in range(4)]
    verify_times(rows,["a"])
    with pytest.raises(ValueError,match="unbalanced"):
        verify_times(rows[:-1],["a"])
    with pytest.raises(ValueError,match="duplicate"):
        verify_times(rows+[rows[0]],["a"])
    rows[0]["b_ns"]="0"
    with pytest.raises(ValueError,match="bad measurement"):
        verify_times(rows,["a"])


def test_group_means_and_ties():
    point,*_=estimate({"a":[math.log(4)],"b":[0.,0.,0.]},False)
    assert point==2
    assert quantile([1.,2.,9.],.75)==5.5
    assert estimate({"a":[0.],"b":[0.]},True)==(1.,1.,1.,1.,1.)


@pytest.mark.parametrize("key,value",[("s1","11"),("moved","1"),("pinned","0"),
                                       ("method","joint"),("keep","0")])
def test_risk_and_budget_fail_closed(key,value):
    d=dict(method="risk",keep="2",move="0",x0="7",x1="11",j0="13",j1="11",q0="13",
           q1="11",r0="6",r1="15",s0="13",s1="15",pinned="1",moved="0")
    decision(d)
    with pytest.raises(ValueError):
        decision({**d,key:value})


def test_pressure_masks_are_observed():
    rows=[r for r in records(DATA,"decisions") if r["method"]=="prefix" and r["case"].startswith("slot_")]
    assert len(rows)==192
    assert all((int(r["pinned"])==1)==r["case"].endswith("_late") for r in rows)
    assert all(int(r["extended"])==int("_relay_" in r["case"]) for r in rows)
    # Y is the final numbered node on the three with-tail variants.
    # A slow, unique independent Y has rank 7 or <=4.25. X has rank 5.
    assert all(float(r["r1"])>float(r["r0"]) for r in rows if r["pinned"]=="1")


def test_static_trace_rejects_bad_order():
    graph=([(1.,2.),(1.,2.)],{(0,1,0):0.},[(0,1.,2.)],[(0,1,1.,0.)])
    def sample(order):
        return deque([["slot",*order],["task","0","0","0","0","1"],["task","1","0","1","1","2"]])
    assert validate_trace(sample("01"),graph,"both")[0][0]==2
    with pytest.raises(ValueError,match="slot"):
        validate_trace(sample("10"),graph,"full")


def test_chain_tracks_link_blocker():
    trace=deque(line.split() for line in """slot 0
slot 1
slot 2
slot 3
task 0 0 0 0 1
task 1 1 0 0 2
task 2 2 4 4 5
task 3 3 5 5 6
transfer 0 0 2 0 3 1 0 1
hop 0 0 1 4 0 0
transfer 1 1 3 0 1 1 0 1
hop 0 0 4 5 2 0""".splitlines())
    rows=chain(trace,{("0","2","0"):"t0",("1","3","0"):"t1"})
    assert [r["cause"] for r in rows]==["root","dependency","link","dependency"]
    assert rows[0]["event"]=="t0" and rows[-1]["end"]==6


def test_two_kinds_of_risk_change_have_opposite_signs():
    data=[dict(case="a",extended="1",joint=j,risk=r,keep_m="10",move_m="9")
          for j,r in [("0","1"),("1","0")]]
    row=interventions(data,{"one":["a"]})[-1]
    assert row["new"]==row["veto"]==row["worse"]==row["better"]==1


def test_point_estimates_from_independent_pairs():
    design=read(CAT)
    runs={(r["case"],r["method"]):float(r["makespan"]) for r in records(DATA,"runs")}
    assert len(runs)==540*len(METHODS)
    table=[r for r in read(HERE/"tables/effects.csv") if r["support"]]
    assert len(table)==6
    for row in table:
        pairs=[runs[c["case"],row["a"]]/runs[c["case"],row["b"]] for c in design
               if c["family"]==row["layer"]]
        # The two primary panels both have exactly four variants per base.
        assert math.isclose(geometric_mean(pairs),float(row["R"]),rel_tol=1e-9)
        assert (float(row["adjusted_low"])>1)==(row["support"]=="1")
