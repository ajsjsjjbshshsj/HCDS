"""Boundary cases and corruption tests for the independent reconstruction."""
import math
import pytest

from study814 import HERE, CAT, EX, read, verify_lock, history
from verify814 import METHODS, DATA, records, time_check, TIMED
from check814 import ROUNDS, charge, propagate, pick, check_passes, witness
from report814 import MAIN, interval, contrast
from dev814 import check


def test_disjoint_and_locked():
    rows=read(CAT)
    prior=history()|{r["shape_sha256"] for s in ("adaptive811","diverse812","critical813")
                     for r in read(EX/s/"manifest.csv")}
    fresh={r["shape_sha256"] for r in rows}
    assert len(fresh)==96 and not fresh & prior
    assert len({r["input_sha256"] for r in rows})==384
    assert len(METHODS)==49 and len(TIMED)==8 and sum(map(len,MAIN.values()))==10
    verify_lock(DATA)
    assert (HERE/"development.csv").exists()
    check()


def cascade():
    a,b,c,d=(0,5,0,0),(1,3,0,0),(1,3,0,1),(2,4,0,0)
    graph=([],{0:0,1:0,2:0,a:1,b:2,c:3,d:4,3:4,4:5,5:6},
           {0:1,1:2,2:4,a:3,b:1,c:1,d:1,3:2,4:4,5:1},
           {3:[c],4:[d],5:[a]},{a:0,b:1,c:b,d:2},{},{})
    return graph,{a:0,b:0,c:1,d:1}


def test_downstream_release_and_early_exit():
    g,links=cascade()
    assert list(propagate(g,links))==[(11,1,1),(9,0,0)]
    g[2][2]=5
    assert list(propagate(g,links))==[(11,0,0)]


def test_corrupt_pass():
    g,links=cascade()
    rows=[dict(case="c",round="wave",end=v,drops=str(i),dirty=str(i),
               **{"pass":str(1-i)}) for v,i in [("11",1),("9",0)]]
    assert check_passes("c","wave",g,links,iter(rows),(11,1),9)==[11,9]
    rows[0]["dirty"]="0"
    with pytest.raises(ValueError,match="wrong propagation"):
        check_passes("c","wave",g,links,iter(rows),(11,1),9)


def test_revised_below_plan():
    bank={m:({},11.,0.,0.) for m in ROUNDS}
    bank["serial"]=({},10.,0.,0.)
    series={m:[11.,9.] for m in ROUNDS}
    series["serial"]=[10.]
    assert pick(bank,series,"floor_stop")=="serial"
    assert pick(bank,series,"first_raw")=="serial"
    assert pick(bank,series,"repair_stop")=="full"
    for k in (-40,0,40):
        b=math.ldexp(1.,k)
        assert charge(0,math.ulp(b),b)==0
        assert charge(charge(0,b/2,b),b/2,b)<=b
        assert charge(charge(0,b,b),b/2,b)>b


def test_partial_cut_proof():
    g=([],{}, {0:3.,1:4.,2:1.},{},{},{},{})
    plan=({0:3.,1:7.,2:8.},8.,0.,0.)
    r=dict(round="full",incumbent="6",planned="7",limit="6",tasks="2",last="1",
           finish="7",certified="1",trials="2",excluded="0",probes="0",stop="3",score="0",risk="0")
    proof=dict(path="4",load=str(charge(charge(0,3,6),4,6)),sweeps="0")
    args=(6.,"repair_stop",plan,g,{},[0,0,0],[8.],[[],[],[]],[3.,4.,1.],[[0]]*3)
    assert witness(r,proof,*args)==6
    with pytest.raises(ValueError,match="path or volume"):
        witness(r,dict(proof,load="7"),*args)
    with pytest.raises(ValueError,match="stopping witness"):
        witness(dict(r,stop="4"),proof,*args)


def test_time_order():
    times=[r for p in "12" for r in records(DATA,"time"+p)]
    cases={r["case"] for r in read(CAT)}
    assert len(times)==24576
    time_check(times,cases)
    with pytest.raises(ValueError,match="missing block"):
        time_check(times[:-8],cases)
    times[0]["method"]=times[1]["method"]
    with pytest.raises(ValueError,match="unbalanced"):
        time_check(times,cases)


def test_group_interval():
    assert interval({"g":[math.log(4)]*4,"h":[0.]},True,False)[0]==pytest.approx(2)
    assert interval({"g":[4.]*4,"h":[0.]},False,False)[0]==2
    design={c:dict(group=c) for c in "abc"}
    values={(c,"first"):3. for c in design}|{(c,"final"):0. for c in design}
    assert contrast(design,design,("general","rack"),"E","first","final",values)["support"]==1
    assert contrast(design,design,("general","direct"),"E","first","final",values)["support"]==""


def test_equivalent_and_nondegrading():
    runs={(r["case"],r["method"]):r for r in records(DATA,"runs")}
    for c in {c for c,m in runs}:
        ref=runs[c,"repair_all"]
        assert all(runs[c,m][k]==ref[k] for m in ("repair_slot","repair_stop")
                   for k in ("pick","trace","makespan","predicted"))
        assert float(ref["makespan"])==min(float(runs[c,m]["makespan"]) for m in ROUNDS)
        assert int(runs[c,"repair_stop"]["trials"])<=int(runs[c,"repair_slot"]["trials"])<=int(ref["trials"])


def test_finish_plateau_is_not_convergence():
    steps=[r for r in records(DATA,"passes") if
           r["case"]=="general_814101_rack_p4" and r["round"]=="wave"]
    assert [int(r["drops"]) for r in steps]==[34,12,2,1,0]
    assert steps[1]["end"]==steps[2]["end"]!=steps[-1]["end"]
