"""Audit archives and pairings. Reuse the original checks for the original reference plans."""
import json
import math

from study816 import ART, LOCK, HERE, CAT, digest, verify_lock, read, require, blocks, _graph
from verify811 import records, validate_trace, number, serial_check, ROUNDS
from verify813 import measure
from check813 import resource_graph
from check816 import METHODS as ENGINES, check_case, GRID

DATA=HERE/"archive"
FROZEN="789fb0f60064f9c799614e5804ed676498498517"
METHODS="fcfs strict heft cpop noqueue peft serial joint both".split()+ROUNDS[:-1]+ENGINES
TIMED=GRID+["repair_stop","exact","once"]


def audit(path,design,runs):
    events=iter(blocks(path/"trace.txt.gz"))
    plans=iter(blocks(path/"plans.txt.gz"))
    rounds=iter(records(path,"rounds"))
    decisions=iter(records(path,"gates"))
    passes=iter(records(path,"passes"))
    cert=iter(records(path,"certificates"))
    distinct=0
    details=[]
    for c,raw in blocks(path/"dag.txt.gz"):
        g=_graph(raw,design[c])
        tasks,edges,ps,_=g
        require(len({p[0] for p in ps})>1 and any(edges.values()),"outside communication study")
        feasible=[{p for p,(_,_,cap) in enumerate(ps) if cap>=mb} for _,mb in tasks]
        budget=sum(map(len,feasible))
        probes=sum(len(feasible[u])*len(feasible[v]) for u,v,k in edges)
        available={}
        rows={m:runs[c,m] for m in METHODS}
        require(int(rows["both"]["trials"])==budget,"8.9 trial count")
        for method,row in rows.items():
            key=row["trace"]
            if key not in available:
                name,trace=next(events)
                require(name==key==c+"."+method,"record order")
                if key==rows["serial"]["trace"]:
                    serial_check(trace,tasks,ps)
                available[key]=validate_trace(trace,g,method)
                distinct+=1
            values,assigned=available[key]
            for k,v in zip(("makespan","compute","service","wait","utilization"),values):
                val=number(row[k])
                require(v==val or (method=="strict" and k in ("service","wait","utilization")
                        and math.isclose(val,v,rel_tol=1e-12)),"replay metric "+k)
            if method=="serial":
                require(len(set(assigned))==1 and row["predicted"]==row["makespan"]
                        and number(row["service"])==0,"invalid single processor")
        graphs={}
        channels={}
        assignments={}
        bank={}
        for m in ROUNDS[:-1]:
            name,plan=next(plans)
            require(name==c+"."+m,"round label")
            record=rows[m]
            bank[m]=measure(plan,g,available[record["trace"]][1])
            assignments[m]=available[record["trace"]][1]
            graphs[m]=resource_graph(g,bank[m][0],assignments[m],plan)
            channels[m]={tuple(map(int,h[1:5])):int(h[5]) for h in plan}
            require(bank[m][1]==number(record["predicted"]) and int(record["trials"])==budget and
                    int(record["probes"])==(probes if m.endswith("_q") else 0),"library mismatch")
        for a,b in zip(ROUNDS[:3],ROUNDS[3:6]):
            require(list(bank[a][0])==list(bank[b][0]),"order mismatch")
        one=number(rows["serial"]["predicted"])
        bank["serial"]=({},one,0.,one)
        logs={}
        proofs={}
        gates={}
        for engine in ENGINES:
            logs[engine]={}
            proofs[engine]={}
            if engine in GRID:
                gates[engine]={}
            for m in ROUNDS:
                def take(stream):
                    r=next(stream)
                    require((r["case"],r["engine"],r["round"])==(c,engine,m),"round index")
                    return r
                if engine in GRID and m!="serial":
                    gates[engine][m]=take(decisions)
                logs[engine][m]=take(rounds)
                proofs[engine][m]=take(cert)
                details.append(logs[engine][m])
        check_case(c,g,rows,logs,proofs,bank,graphs,channels,assignments,feasible,gates,passes)
    require(next(cert,None) is None and next(decisions,None) is None,"unused gate proofs")
    require(next(passes,None) is None,"extra passes")
    require(next(plans,None) is None,"extra library records")
    require(next(events,None) is None and next(rounds,None) is None,"extra records")
    print(distinct,"distinct traces",len(details),"rounds")
    return details


def time_check(rows,design):
    order={}
    for r in rows:
        key=r["case"],r["phase"],r["pair"],r["reverse"]
        seq=order.setdefault(key,[])
        require(int(r["position"])==len(seq) and int(r["ns"])>0,"invalid clock row")
        seq.append(r["method"])
    require(set(order)=={(c,p,i,j) for c in design for p in "12" for i in "01" for j in "01"},
            "missing block")
    for (c,p,i,j),seq in order.items():
        require(sorted(seq)==sorted(TIMED) and seq==order[c,p,i,str(1-int(j))][::-1],
                "unbalanced order")


def verify(path=DATA):
    verify_lock(path)
    meta=json.loads((path/"run.json").read_bytes())
    require(meta["commit"]==FROZEN and meta["lock"]==digest(LOCK) and meta["manifest"]==digest(CAT),
            "wrong freeze")
    require(meta["affinity_1"]==meta["affinity_2"] and
            meta["affinity_1"].startswith("timing thread mask "),"different CPU")
    files=[f if f=="design.csv" else f+".gz" for f in ART]
    require(meta["files"]=={f:digest(path/f) for f in files},"damaged evidence")
    design={r["case"]:r for r in read(CAT)}
    raw=list(records(path,"runs"))
    runs={(r["case"],r["method"]):r for r in raw}
    require(len(raw)==len(runs) and set(runs)=={(c,m) for c in design for m in METHODS},"missing run")
    detail=audit(path,design,runs)
    times=[]
    for phase in "12":
        for r in records(path,"time"+phase):
            require(r["phase"]==phase,"clock phase")
            times.append(r)
    time_check(times,design)
    print(len(design),"configs",len(runs),"runs",len(times),"timings")
    return design,runs,detail,times


if __name__=="__main__":
    verify()
