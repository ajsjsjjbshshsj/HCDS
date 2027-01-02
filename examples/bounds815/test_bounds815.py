"""Boundary cases and corruption tests for the independent reconstruction."""
import math
import pytest

from study815 import HERE, CAT, EX, read, verify_lock, history
from verify815 import METHODS, DATA, records, time_check, TIMED
from check815 import certificates, cutoff, prefix
from report815 import MAIN, interval, contrast, SWITCHES
from dev815 import check


def test_disjoint_and_locked():
    rows=read(CAT)
    prior=history()|{r["shape_sha256"] for s in ("adaptive811","diverse812","critical813","repair814")
                     for r in read(EX/s/"manifest.csv")}
    fresh={r["shape_sha256"] for r in rows}
    assert len(fresh)==96 and not fresh & prior
    assert len({r["input_sha256"] for r in rows})==384
    assert len(METHODS)==58 and len(TIMED)==10 and len(MAIN)==6
    verify_lock(DATA)
    assert (HERE/"development.csv").exists()
    check()


def cascade():
    a,b,c,d=(0,5,0,0),(1,3,0,0),(1,3,0,1),(2,4,0,0)
    graph=([],{0:0,1:0,2:0,a:1,b:2,c:3,d:4,3:4,4:5,5:6},
           {0:1,1:2,2:4,a:3,b:1,c:1,d:1,3:2,4:4,5:1},
           {3:[c],4:[d],5:[a]},{a:0,b:1,c:b,d:2},{},{})
    return graph,{a:0,b:0,c:1,d:1}


def test_time_order():
    times=[r for p in "12" for r in records(DATA,"time"+p)]
    cases={r["case"] for r in read(CAT)}
    assert len(times)==30720
    time_check(times,cases)
    with pytest.raises(ValueError,match="missing block"):
        time_check(times[:-10],cases)
    times[0]["method"]=times[1]["method"]
    with pytest.raises(ValueError,match="unbalanced"):
        time_check(times,cases)


def test_frozen_prefix_and_tie():
    g,links=cascade()
    series=list(certificates(g,links))
    assert series==[(11,4,9),(9,None,None)]
    assert cutoff(series,8,True,False)==(5,1,1,4,9)
    assert cutoff(series,9,True,False)==(0,2,1,4,9)
    assert cutoff(series,8,False,False)==(0,2,0,0,0)
    assert cutoff(series,math.nextafter(9.,0.),True,False)[0]==0
    g[2][2]=5
    assert list(certificates(g,links))==[(11,None,None)]


def test_once_and_overprediction():
    series=[(11,3,6),(10,4,7),(7,None,None)]
    assert cutoff(series,8,True,False)==(0,3,2,4,7)
    assert cutoff(series,8,False,True)==(0,2,0,0,0)
    assert cutoff(series,11,True,False)==(0,3,0,0,0)


def test_final_link_capacity():
    a,b=(0,2,0,0),(1,2,0,0)
    graph=([],{0:0,1:0,2:8},{0:4.,1:4.,2:1.,a:2.,b:2.},{2:[a,b]},{a:0,b:1},{},{})
    def run(bound,enabled,other=0):
        return prefix({0:4.,1:4.,2:9.},graph,{a:0,b:other},[0,1,2],[bound]*3,bound,enabled)
    assert run(8.,True)[2]==4
    assert run(8.,True)[-1]==pytest.approx(8)
    assert run(8.,False)[2]==run(9.,True)[2]==run(8.,True,1)[2]==0


def test_slot_predecessor_after_insertion():
    graph=([],{0:6.,1:0.,2:3.},{0:1.,1:3.,2:2.},{},{},{},{})
    args=({0:7.,1:3.,2:5.},graph,{},[0]*3,[8.,8.,4.],8.)
    assert prefix(*args,True)[-2]==3
    assert prefix(*args,True)[2]==4
    assert prefix(*args,False)[2]==0


def test_pairing_and_familywise_gate():
    assert len(set(SWITCHES))==12
    assert interval({"g":[math.log(4)]*4,"h":[0.]},False)[0]==pytest.approx(2)
    design={c:dict(group=c) for c in "abc"}
    values={(c,"once"):2. for c in design}|{(c,"exact"):1. for c in design}
    def run(layer,metric="T",phase="both"):
        return contrast(design,design,layer,metric,"once","exact",values,phase)
    result=run(("general","all"))
    assert result["support"]==1 and result["adjlo"]==pytest.approx(2)
    assert run(("sync","direct"))["support"]==""
    assert run(("skew","rack"))["support"]==""
    assert run(("sync","all"),"M")["support"]==""
    assert run(("sync","all"),phase="2")["support"]==""


def test_equal_decisions_and_once_reference():
    runs={(r["case"],r["method"]):r for r in records(DATA,"runs")}
    for c in {r["case"] for r in read(CAT)}:
        for a,b in [("exact","repair_all"),("exact","repair_stop"),("once","once_raw")]:
            assert all(runs[c,a][k]==runs[c,b][k] for k in ("pick","trace","makespan","predicted"))


def test_archived_recovery_and_certificate():
    # Regression only. The archived decisions were frozen before inspection.
    a,b="general_815100_rack_p8","general_815113_rack_p8"
    def get(t,c,m):
        return [r for r in records(DATA,t) if r["case"]==c and r["round"]==m
                and r.get("engine","exact")=="exact"]
    entry,=get("rounds",a,"ca_topo")
    cert,=get("certificates",a,"ca_topo")
    seq=get("passes",a,"ca_topo")
    assert entry["stop"]=="5" and int(cert["sweeps"])==2<len(seq)==5
    assert float(entry["incumbent"])<float(cert["lower"])<=float(seq[-1]["end"])
    entry,=get("rounds",b,"topo_q")
    seq=get("passes",b,"topo_q")
    assert float(seq[1]["end"])>1332>float(seq[-1]["end"])
    assert seq[-2]["end"]==seq[-1]["end"] and int(seq[-2]["drops"])>0
    assert entry["stop"]=="0"


def test_median_sensitivity_is_descriptive():
    from report815 import clocks, sensitivity
    # Speedups within each process need not survive pooling eight measurements.
    times=[]
    for phase,old,new in [("1",[9,25,30,32],[21,22,25,28]),("2",[7,7,7,8],[5,5,5,6])]:
        for method in ("repair_stop","off","once","exact"):
            for i,t in enumerate(new if method=="exact" else old):
                times.append(dict(case="c",phase=phase,pair=i//2,reverse=i%2,method=method,ns=t))
    phases={p:clocks(times,p) for p in ("1","2","both")}
    r=next(sensitivity({"c":dict(family="general",network="direct")},times,phases))
    assert r["loss_both"]>0 and r["loss_1"]<0 and r["loss_2"]<0
    assert r["faster"]==7 and r["paired_loss"]<0
