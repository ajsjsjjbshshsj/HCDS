"""Gating rules, audit failure paths, pairing and held-out evidence."""
import math
import pytest
from study816 import HERE, CAT, EX, read, verify_lock, history
from verify816 import METHODS, DATA, records, time_check, TIMED
from check816 import validate_gate, GRID
from dev816 import check, forks, join, seal
from report816 import MAIN, pair, clocks, contrasts, contrast, interval


def test_history():
    rows=read(CAT)
    previous=history()|{r["shape_sha256"] for s in ("adaptive811","diverse812","critical813",
                                                   "repair814","bounds815") for r in read(EX/s/"manifest.csv")}
    fresh={r["shape_sha256"] for r in rows}
    assert len(fresh)==104 and not fresh & previous
    assert len({r["input_sha256"] for r in rows})==416
    assert len(METHODS)==31 and len(TIMED)==12 and len(MAIN)==8
    verify_lock(DATA)
    check()


def test_fork_and_incumbent():
    edges=[(0,1,0),(0,2,1),(0,3,2),(1,3,0)]
    assert forks(edges)==2
    assert forks(edges+[(0,1,3)])==1
    assert join(8,2,16,16)
    assert not join(9,2,16,16)
    assert join(9,0,6,16)
    assert not join(9,0,math.nextafter(6.,7.),16)


def test_overrun_and_multihop():
    one=[(0,1,0,0),(2,4,1,0)]
    many=one+[(2,4,1,1),(3,4,0,0)]
    assert seal(many,17.,16.)==(False,0)
    assert seal(many,math.nextafter(17.,18.),16.)==(True,2)
    assert seal(one,18.,16.)==(False,2)
    assert seal([],18.,16.)==(False,0)


def test_reject_wrong_gate():
    row=dict(branches="2",join="1",eligible_s="1",seal="0",inspected="0")
    validate_gate(row,True,False,True,2,0)
    for k in row:
        with pytest.raises(ValueError,match="activation"):
            validate_gate(dict(row,**{k:"9"}),True,False,True,2,0)


def test_order_and_block_identity():
    rows=[r for p in "12" for r in records(DATA,"time"+p)]
    cases={r["case"] for r in read(CAT)}
    assert len(rows)==39936
    time_check(rows,cases)
    assert clocks(rows)==clocks(reversed(rows))
    with pytest.raises(ValueError,match="missing block"):
        time_check(rows[:-12],cases)
    rows[0]["method"]=rows[1]["method"]
    with pytest.raises(ValueError,match="unbalanced"):
        time_check(rows,cases)


def test_speed_regime_reversal():
    old=[9,25,30,32,7,7,7,8]
    new=[21,22,25,28,5,5,5,6]
    assert pair(old,new,"pooled")[0]<0
    for phase in ("both","1","2"):
        assert pair(old,new,phase)[0]>0
        assert pair(old,new,phase)[0]==pytest.approx(-pair(new,old,phase)[0])
    with pytest.raises(ValueError,match="clock input"):
        pair(old,new[:-1],"both")


def test_formal_contrasts():
    assert len(set(contrasts()))==len(contrasts())
    assert {(a,"adaptive") for a in MAIN}<=set(contrasts())
    assert interval({"a":[math.log(4)]*4,"b":[0.]},False)[0]==pytest.approx(2)
    design={c:dict(group=c) for c in "abc"}
    points={c:(math.log(2),-2,4,2) for c in design}
    def run(layer,metric="T",phase="both"):
        return contrast(design,design,layer,metric,"exact","adaptive",points,phase)
    assert run(("general","all"))["support"]==1
    assert run(("sync","rack"))["adjlo"]==pytest.approx(2)
    assert run(("sync","direct"))["support"]==""
    assert run(("mixed","rack"))["support"]==""
    assert run(("general","all"),"M")["support"]==""
    assert run(("sync","all"),phase="pooled")["support"]==""


def test_equal_winners():
    runs={(r["case"],r["method"]):r for r in records(DATA,"runs")}
    for c in {r["case"] for r in read(CAT)}:
        for method in GRID+["repair_stop","exact"]:
            assert all(runs[c,method][k]==runs[c,"repair_all"][k]
                       for k in ("pick","trace","makespan","predicted"))
        assert float(runs[c,"adaptive"]["makespan"])<=float(runs[c,"once"]["makespan"])


def test_failure_to_check_is_never_a_stop():
    bykey={(r["case"],r["engine"],r["round"]):r for r in records(DATA,"rounds")}
    gates=list(records(DATA,"gates"))
    assert len(gates)==416*6*9
    for g in gates:
        r=bykey[g["case"],g["engine"],g["round"]]
        assert (g["eligible_s"]=="0")==(r["stop"] in ("3","4"))
        if r["stop"]=="5":
            assert g["seal"]==g["eligible_s"]=="1"
        if g["engine"]=="j0s0":
            assert g["seal"]==g["join"]==g["branches"]==g["inspected"]=="0"


def test_missed_slot_cut_and_retained_score():
    # Frozen mixed workload. These checks never feed the activation policy.
    def selected(name):
        return {r["engine"]:r for r in records(DATA,name)
                if r["case"]=="mixed_816405_rack_p8" and r["round"]=="wave_q"}
    r=selected("rounds")
    g=selected("gates")["adaptive"]
    cert=selected("certificates")["exact"]
    assert g["branches"]=="6" and g["join"]=="0"
    assert r["exact"]["stop"]=="4" and float(cert["path"])>float(r["exact"]["limit"])
    assert int(r["adaptive"]["trials"])-int(r["exact"]["trials"])==206
    assert r["adaptive"]["stop"]=="0"
    assert float(r["adaptive"]["score"])>float(r["adaptive"]["incumbent"])


def test_gate_can_miss_or_capture_a_sealed_prefix():
    seq={(r["case"],r["round"],r["engine"]):r for r in records(DATA,"certificates")}
    a,b=("general_816103_rack_p8","wave"),("general_816111_rack_p8","ca_topo")
    assert int(seq[a+("adaptive",)]["sweeps"])-int(seq[a+("jas1",)]["sweeps"])==3
    assert int(seq[b+("jas0",)]["sweeps"])-int(seq[b+("adaptive",)]["sweeps"])==5
