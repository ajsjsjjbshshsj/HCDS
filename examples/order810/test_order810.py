"""Failure injection without running any scheduling or clock experiments."""
from collections import Counter
from math import sqrt
import pytest

from inputs810 import history, read, rebuild
from study810 import CAT, verify_lock
from verify810 import (DATA, GRID, METHODS, pick, validate_mix, validate_step, TIMED,
                       records, time_check)
from report810 import MAIN, contrast, estimate, layers


def test_lock_and_historical_splits():
    verify_lock()
    rows=read(CAT)
    assert len(rows)==len({r["input_sha256"] for r in rows})==400
    groups={r["group"] for r in rows}
    assert len(groups)==len({r["shape_sha256"] for r in rows})==100
    assert history().isdisjoint({r["shape_sha256"] for r in rows})
    assert set(Counter(r["group"] for r in rows).values())=={4}
    public=rebuild()
    assert len(public)==12 and len({x["family"] for x in public})==4
    panel=layers({r["case"]:r for r in rows})
    assert [len(panel[k]) for k in ("general","sync","public_native","public_high")]==[192,160,24,24]
    assert len(METHODS)==20 and len(MAIN)==9


def test_relative_margin_and_ties():
    times=[12,10,10,11,12,12]
    assert pick(times,True)==0 and pick(times,False)==1
    assert pick([13]+times[1:],True)==1
    with pytest.raises(ValueError):
        pick([float("nan")]+times[1:],True)


def test_guard_trace_alias_and_budget():
    rows={}
    for row in records(DATA,"runs"):
        rows[row["method"]]=row
        if len(rows)==len(METHODS):
            break
    validate_mix(rows,"guard6")
    old=rows["guard6"].copy()
    for k,v in (("pick","missing"),("trials","1"),("trace","wrong"),("delayed","-1")):
        rows["guard6"]=dict(old,**{k:v})
        with pytest.raises(ValueError):
            validate_mix(rows,"guard6")


def test_tie_score_cannot_override_eft():
    good=dict(chosen=1,eft=0,eft_s=2,chosen_s=10,base_score=14,score=11)
    validate_step(good,"wave_q",1,{0,1})
    with pytest.raises(ValueError,match="tie"):
        validate_step(dict(good,score=14),"wave_q",1,{0,1})
    with pytest.raises(ValueError):
        validate_step(good,"wave_q",0,{0,1})
    with pytest.raises(ValueError):
        validate_step(good,GRID[0],1,{0,1})


def test_sampling_unit_and_threshold():
    d={c:dict(group="a" if c!="z" else "b") for c in "xyz"}
    m={(c,"a"):10 for c in d}
    m.update({("x","b"):11,("y","b"):11,("z","b"):20})
    stats=contrast(d,d,"example","a","b",m)
    assert stats["ratio"]==pytest.approx(1/sqrt(2.2))
    assert stats["over10"]==1 and stats["losses"]==3
    assert stats["worst"]==stats["absolute"]=="z" and stats["adjlo"]==""
    assert estimate({"a":[0,0],"b":[0]},True)==(1,1,1,1,1)


def test_clocks_reject_deleted_and_repeated_rows():
    rows=[dict(case="x",a=a,b=b,phase=p,round=i,order=("AB","BA")[i%2],a_ns=3,b_ns=5)
          for a,b in TIMED for p in "12" for i in range(4)]
    time_check(rows,["x"])
    with pytest.raises(ValueError,match="unbalanced"):
        time_check(rows[:-1],["x"])
    with pytest.raises(ValueError,match="clock"):
        time_check(rows+[rows[0]],["x"])


def test_development_controls_unchanged():
    from verify89 import DATA as old
    reference={(r["case"],r["method"]):r for r in records(old,"runs")}
    dev=list(records(DATA.parent,"development"))
    assert len(dev)==348*20
    common=0
    for r in dev:
        prev=reference.get((r["case"],r["method"]))
        if prev:
            common+=1
            for k in ("makespan","compute","service","wait","utilization"):
                assert r[k]==prev[k]
    assert common==348*9


def test_recompute_all_formal_effects_independently():
    from statistics import geometric_mean
    import math
    raw={(r["case"],r["method"]):float(r["makespan"]) for r in records(DATA,"runs")}
    assert len(raw)==400*20
    rows=[r for r in read(DATA.parent/"tables/effects.csv") if r["support"]]
    assert len(rows)==18
    for r in rows:
        # Exactly four configurations per base in the two formal panels.
        pairs=[raw[c,r["a"]]/raw[c,r["b"]] for c in layers({x["case"]:x for x in read(CAT)})[r["layer"]]]
        assert math.isclose(geometric_mean(pairs),float(r["ratio"]),rel_tol=1e-9)
        assert int(r["wins"])+int(r["ties"])+int(r["losses"])==len(pairs)
        assert math.isclose(max(1/x-1 for x in pairs),float(r["max_loss"]),abs_tol=1e-8)
        assert (float(r["adjlo"])>1)==(r["support"]=="1")
