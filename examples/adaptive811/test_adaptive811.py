"""Read-only regression checks on Step 8.11 policies, budgets and evidence."""
from collections import Counter, defaultdict
import math

import pytest

from inputs811 import history, rebuild, read, csv_bytes
from development import build
from study811 import CAT, verify_lock
from verify811 import (METHODS, DATA, ROUNDS, records, choose, time_check, validate_rounds)
from report811 import layers, estimate, MAIN, contrast, HERE


def test_split_and_manifest():
    verify_lock()
    design={r["case"]:r for r in read(CAT)}
    shapes={r["shape_sha256"] for r in design.values()}
    assert len(shapes)==len({r["group"] for r in design.values()})==87
    assert not shapes.intersection(history())
    assert len({r["input_sha256"] for r in design.values()})==404
    assert {k:len(v) for k,v in layers(design).items()}=={
        "general":160,"sync":128,"strict":4,
        "ms1_native":28,"ms1_high":28,"ms10_native":28,"ms10_high":28}
    assert len(MAIN)==9 and len(METHODS)==27


def test_sources_and_development():
    raw=rebuild()
    assert Counter(r["version"] for r in raw)=={"strict":1,"ms1":14,"ms10":14}
    for r in raw:
        assert (r["strict_status"]=="accepted")==(r["version"]=="strict")
    assert csv_bytes(build())==(HERE/"sweep.csv").read_bytes().replace(b"\r\n",b"\n")


def test_policies():
    bank={m:dict(planned=120,score=120) for m in ROUNDS}
    bank["rank_q"]=dict(planned=100,score=110)
    assert choose(bank,"guard6")[0]==choose(bank,"fixed_s")[0]=="full"
    assert choose(bank,"open_s")[0]==choose(bank,"fast")[0]=="rank_q"
    bank["wave"]=dict(planned=90,score=90)
    bank["serial"]=dict(planned=96,score=96)
    assert choose(bank,"fast")[0]=="serial"
    assert choose(bank,"dynamic6")[0]=="wave"
    assert choose(bank,"dynamic5")[0]=="rank_q"


def test_clock_corruption():
    times=[r for phase in "12" for r in records(DATA,"time"+phase)]
    cases={r["case"] for r in read(CAT)}
    time_check(times,cases)
    with pytest.raises(ValueError,match="missing block"):
        time_check(times[:-6],cases)
    times[0]["method"]=times[1]["method"]
    with pytest.raises(ValueError,match="unbalanced"):
        time_check(times,cases)


def test_failed_stop_and_choice():
    groups=defaultdict(lambda:defaultdict(dict))
    for r in records(DATA,"rounds"):
        groups[r["case"]][r["engine"]][r["round"]]=r
    fast=next(r for logs in groups.values() for r in logs["fast"].values() if r["stopped"]=="1")
    case=fast["case"]
    rows={r["method"]:r for r in records(DATA,"runs") if r["case"]==case}
    logs=groups[case]
    def check():
        validate_rounds(logs,rows,int(logs["bank"]["full"]["tasks"]),
                        int(rows["full"]["trials"]),int(rows["rank_q"]["probes"]))
    check()
    winner=rows["fast"]["pick"]
    rows["fast"]["pick"]="na"
    with pytest.raises(ValueError,match="winner"):
        check()
    rows["fast"]["pick"]=winner
    for k in ("cut","fast"):
        logs[k][fast["round"]]["planned"]=fast["incumbent"]
    with pytest.raises(ValueError,match="unsafe stop"):
        check()


def test_group_weight_and_tail():
    assert estimate({"g":[math.log(4)]*3,"h":[0.]},False)[0]==pytest.approx(2)
    design={s:{"group":s} for s in "abc"}
    m={(s,"fast"):t for s,t in zip("abc",[8.,10.,12.])}
    m.update({(s,"full"):10. for s in "abc"})
    row=contrast(design,design,"general","full","fast",m)
    assert row["over10"]==row["losses"]==row["ties"]==row["wins"]==1
    assert row["worst"]=="c" and row["max_seconds"]==2
    assert row["adjlo"]<=row["lo"]<1<row["hi"]<=row["adjhi"] and not row["support"]


def test_serial_order_capacity_and_ties():
    from verify811 import serial_check
    tasks=[(4,1),(1,3)]
    ps=[(0,8,2),(1,2,4),(2,2,4)]
    slots=[["slot"],["slot","0","1"],["slot"]]
    serial_check(slots,tasks,ps)
    for i in (0,2):
        bad=slots.copy()
        bad[i],bad[1]=bad[1],bad[i]
        with pytest.raises(ValueError,match="serial processor"):
            serial_check(bad,tasks,ps)
