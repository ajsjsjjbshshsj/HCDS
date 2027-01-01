"""Archive invariants, rounding boundaries and deliberate audit failures."""
from collections import deque
import math
import runpy

import pytest

from study812 import HERE, PREV, CAT, read, csv_bytes, verify_lock, history
from verify812 import (ROUNDS, METHODS, DATA, records, select, measure, limits, witness,
                       time_check, up)
from report812 import layers, MAIN, contrast, estimate

sweep=runpy.run_path(str(HERE/'development.py'))['sweep']


def test_disjoint():
    verify_lock()
    rows=read(CAT)
    prior=history()|{r["shape_sha256"] for r in read(PREV/"manifest.csv")}
    shapes={r["shape_sha256"] for r in rows}
    assert len(rows)==len({r["input_sha256"] for r in rows})==384
    assert len(shapes)==len({r["group"] for r in rows})==96 and not prior.intersection(shapes)
    assert {k:len(v) for k,v in layers({r["case"]:r for r in rows}).items()}=={
        "general":160,"sync":128,"skew":96}
    assert len(METHODS)==29 and len(MAIN)==10


def test_regression_and_scale():
    table=list(sweep())
    assert csv_bytes(table)==(HERE/"sweep.csv").read_bytes().replace(b"\r\n",b"\n")
    rows={(r["case"],r["round"]):r for r in read(HERE/"development.csv")}
    for i in (0,2,25):
        case=f"general_{811100+i}_rack_p8"
        bank={}
        for j,name in enumerate(ROUNDS):
            rec=rows[case,str(j)]
            bank[name]=({},float(rec["planned"]),float(rec["disorder"]),0.)
        assert select(bank,"suffix7")[0]==select(bank,"zero7")[0]=="wave"


def test_selection():
    bank={k:({},10,0,10) for k in ROUNDS}
    assert select(bank,"suffix7")[0]=="full"
    bank["wave"]=({},8,4,9)
    bank["serial"]=({},8.25,0,8.25)
    assert select(bank,"suffix7")[0]=="serial"
    assert select(bank,"zero7")[0]==select(bank,"no_single")[0]=="wave"
    assert select(bank,"zero_s")[0]=="serial"
    assert select(bank,"guard6")[0]=="wave"


def test_planned_service_and_inversion():
    # Two independent transfers share a link. The later request has the earlier reservation.
    g=([(1,1)]*4,{(0,2,0):3,(1,3,0):1},[(0,1,2),(1,1,2)],[(0,1,1,0)])
    tasks=[("task",0,0,1),("task",1,0,2),("task",2,1,7),("task",3,1,4)]
    hops=[("hop",1,3,0,0,0,2,3),("hop",0,2,0,0,0,3,6)]
    assert measure(deque(tasks+hops),g,[0,0,1,1])[2]==1
    hops[-1]=("hop",0,2,0,0,0,2,5)
    with pytest.raises(ValueError,match="overlap"):
        measure(deque(tasks+hops),g,[0,0,1,1])


def test_suffix_and_ties():
    order={0:5.,1:8.,2:12.}
    children=[[1],[2],[]]
    fastest=[1.,3.,4.]
    d=limits(order,children,fastest,10.)
    assert 3<=d[0]<4
    row=dict(round="full",certified="1",incumbent="10",tasks="1",last="0",stop="2",
             planned="5",finish="5",limit=str(d[0]),trials="1",probes="0",excluded="0",
             risk="0",score="0")
    assert witness(row,10.,"suffix7",(order,12.,0.,12.),children,fastest,[[0]]*3)==10
    with pytest.raises(ValueError,match="stopping"):
        witness({**row,"limit":"5"},10.,"suffix7",(order,12.,0.,12.),children,fastest,[[0]]*3)
    with pytest.raises(ValueError,match="unsafe"):
        witness(row,10.,"suffix7",(order,10.,0.,10.),children,fastest,[[0]]*3)
    for i in (-30,0,30):
        a=math.ldexp(.1,i)
        b=math.ldexp(.2,i)
        assert a<=limits([0,1],[[1],[]],[1,b],a+b)[0]
    assert up(1.)>1.


def test_clock_blocks():
    rows=[r for phase in "12" for r in records(DATA,"time"+phase)]
    cases={r["case"] for r in read(CAT)}
    assert len(rows)==27648
    time_check(rows,cases)
    with pytest.raises(ValueError,match="missing block"):
        time_check(rows[:-9],cases)
    rows[0]["method"]=rows[1]["method"]
    with pytest.raises(ValueError,match="unbalanced"):
        time_check(rows,cases)


def test_group_inference():
    assert estimate({"a":[math.log(4)]*4,"b":[0.]},False)[0]==pytest.approx(2)
    names="abc"
    design={n:{"group":n} for n in names}
    m={(n,"suffix7"):v for n,v in zip(names,(10.,11.,14.))}
    m.update({(n,"zero7"):10. for n in names})
    row=contrast(design,names,"general","zero7","suffix7",m)
    assert row["over10"]==1 and row["worst"]=="c" and row["absolute"]=="c"
    assert row["adjlo"]<=row["lo"]<=row["hi"]<=row["adjhi"] and not row["support"]
    assert contrast(design,names,"skew","zero7","suffix7",m)["support"]==""


def test_deadline_attribution():
    from report812 import suffix_effect
    a=dict(case="a",round="wave",engine="both7",incumbent="7",last="5",finish="8",
           limit="7",tasks="6",trials="18",probes="90",stop="1")
    b=dict(a,engine="suffix7",tasks="4",trials="10",probes="43",stop="2")
    x,=suffix_effect([a,b])
    assert not x["new_stop"] and x["saved_tasks"]==2 and x["saved_trials"]==8
    y,=suffix_effect([dict(a,stop="0"),b])
    assert y["new_stop"] and y["saved_probes"]==47
    with pytest.raises(ValueError,match="no earlier"):
        list(suffix_effect([a,dict(b,tasks="6")]))
