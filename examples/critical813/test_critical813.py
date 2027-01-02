"""Archive invariants, rounding boundaries and deliberate audit failures."""
import math

import pytest

from study813 import HERE, EX, PREV, CAT, read, csv_bytes, verify_lock, history
from verify813 import (ROUNDS, METHODS, DATA, records, witness,
                       time_check)
from report813 import layers, MAIN, contrast, estimate

from calibrate813 import sweep
from check813 import resource_graph, project, decision


def test_disjoint():
    verify_lock()
    rows=read(CAT)
    prior=history()|{r["shape_sha256"] for r in read(EX/"adaptive811/manifest.csv")}|{r["shape_sha256"] for r in read(PREV/"manifest.csv")}
    shapes={r["shape_sha256"] for r in rows}
    assert len(rows)==len({r["input_sha256"] for r in rows})==384
    assert len(shapes)==len({r["group"] for r in rows})==96 and not prior.intersection(shapes)
    assert {k:len(v) for k,v in layers({r["case"]:r for r in rows}).items()}=={
        "general":160,"sync":128,"skew":96}
    assert len(METHODS)==40 and len(MAIN)==10


def test_development():
    assert csv_bytes(list(sweep()))==(HERE/"sweep.csv").read_bytes().replace(b"\r\n",b"\n")


def test_slot_and_link():
    g=([(w,1) for w in (1,2,1,5,1)],{(0,2,0):3,(1,3,0):1},
       [(p//2,1,1) for p in range(4)],[(0,1,1,0)])
    h=[("hop",1,3,0,0,0,2,3),("hop",0,2,0,0,0,3,6)]
    graph=resource_graph(g,dict(enumerate([1,2,7,8,9])),[0,1,2,3,3],h)
    assert project(graph,"complete")== (11,0,0,1)
    assert project(graph,"no_slot")== (10,0,0,0)
    assert project(graph,"no_link")== (9,0,0,1)


def test_propagation_and_ties():
    # The earlier long message displaces the short one on link A.
    # On link B, arrivals 3,4 become 5,4. Two exits tie at 8.
    a,b,x,y=(0,5,0,0),(1,3,0,0),(1,3,0,1),(2,4,0,0)
    graph=([0,1,a,b,2,x,y,3,4,5],{a:1,b:2,x:3,y:4},
           {0:1,1:2,2:4,a:3,b:1,x:1,y:1,3:2,4:1,5:1},{3:[x],4:[y],5:[a]},
           {a:0,b:1,x:b,y:2},{},{b:a,y:x})
    assert project(graph,"complete")== (8,1,1,0)
    assert project(graph,"local")== (6,0,0,0)


def test_initial_winner_and_guard():
    bank={m:({},10,0,0) for m in ROUNDS}
    features={"complete":{m:(9,0,0,0) for m in ROUNDS}}
    features["complete"]["full"]=(9,3,0,1)
    assert decision(bank,features,"chain_stop")=="full"
    assert decision(bank,features,"guard_any")=="serial"
    features["complete"]["full"]=(10,3,2,1)
    assert decision(bank,features,"no_guard")=="full"
    assert decision(bank,features,"chain_stop")=="serial"
    bank["serial"]=({},10*1.025,0,0)
    assert decision(bank,features,"chain_stop")=="full"


def test_score_floor_and_unsafe_stop():
    r=dict(round="full",certified="1",incumbent="10",tasks="1",last="0",stop="0",
           planned="5",finish="5",limit="10",trials="1",probes="0",excluded="0",
           risk="0",score="5")
    args=(10.,"chain_stop",({0:5.},5.,2.,5.),[[]],[1.],[[0]])
    assert witness(r,*args,3.)==5.
    with pytest.raises(ValueError,match="objective"):
        witness(r,*args,6.)
    with pytest.raises(ValueError,match="stopping"):
        witness(dict(r,stop="2"),*args,3.)


def test_clock_blocks():
    rows=[r for phase in "12" for r in records(DATA,"time"+phase)]
    cases={r["case"] for r in read(CAT)}
    assert len(rows)==24576
    time_check(rows,cases)
    with pytest.raises(ValueError,match="missing block"):
        time_check(rows[:-8],cases)
    rows[0]["method"]=rows[1]["method"]
    with pytest.raises(ValueError,match="unbalanced"):
        time_check(rows,cases)


def test_group_inference():
    assert estimate({"a":[math.log(4)]*4,"b":[0.]},False)[0]==pytest.approx(2)
    names="abc"
    design={n:{"group":n} for n in names}
    m={(n,"chain_stop"):v for n,v in zip(names,(10.,11.,14.))}
    m.update({(n,"zero7"):10. for n in names})
    row=contrast(design,names,"general","zero7","chain_stop",m)
    assert row["over10"]==1 and row["worst"]=="c" and row["absolute"]=="c"
    assert row["adjlo"]<=row["lo"]<=row["hi"]<=row["adjhi"] and not row["support"]
    assert contrast(design,names,"skew","zero7","chain_stop",m)["support"]==""


def test_chosen_round_and_certificate():
    indexed={(r["case"],r["method"]):r for r in records(DATA,"runs")}
    for c in {c for c,m in indexed}:
        a=indexed[c,"chain_all"]
        b=indexed[c,"chain_stop"]
        assert all(a[k]==b[k] for k in ("trace","pick","makespan","predicted"))
        assert int(b["trials"])<=int(a["trials"])
    complete=[r for r in records(DATA,"features") if r["view"]=="complete"]
    assert len(complete)==384*6
    assert all(float(r["projected"])==float(indexed[r["case"],r["round"]]["makespan"])
               for r in complete if r["inversions"]=="0")
    assert any(float(r["projected"])!=float(indexed[r["case"],r["round"]]["makespan"])
               for r in complete if r["critical"]=="0")
