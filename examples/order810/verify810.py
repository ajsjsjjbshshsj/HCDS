"""Replay audit, choice accounting and prospective planning-margin checks."""
import sys
import math
import json
from collections import Counter
from study810 import (ART, LOCK, HERE, CAT, digest, verify_lock, read, require, blocks, _graph)

sys.path.insert(0,str(HERE.parent/"placement89"))
from verify89 import records, validate_trace
from check_replay87 import number

DATA=HERE/"archive"
FROZEN="c4bd7b8fb4f4813f8a1511b963668b801fa1dc1f"
GRID="full ca_topo wave rank_net topo_net wave_net rank_q topo_q wave_q".split()
MIX=["net6","open6","guard6"]
METHODS="fcfs strict heft cpop noqueue peft serial both".split()+GRID+MIX
TIMED=[("full","guard6"),("both","guard6"),("wave","wave_q"),("net6","guard6")]


def pick(times,guard):
    require(len(times)==6 and all(math.isfinite(x) and x>=0 for x in times),"planning time")
    i=min(range(len(times)),key=times.__getitem__)
    return i if not guard or 1.2*times[i]<times[0] else 0


def validate_mix(rows,mode):
    names=GRID[:3]+(GRID[3:6] if mode=="net6" else GRID[6:])
    i=pick([number(rows[m]["predicted"]) for m in names],mode!="open6")
    val=rows[mode]
    require(val["pick"]==names[i],"wrong planned winner")
    for k in ("trace","predicted","makespan","compute","service","wait","utilization"):
        require(val[k]==rows[names[i]][k],"selected output drift")
    for k in ("trials","probes","delayed"):
        require(int(val[k])==sum(int(rows[m][k]) for m in names),"aggregate budget")


def validate_step(r,method,selected,feasible):
    chosen,eft=int(r["chosen"]),int(r["eft"])
    t,f,b,s=[number(r[k]) for k in ("eft_s","chosen_s","base_score","score")]
    require(chosen==selected and chosen in feasible and eft in feasible and t<=f and
            f<=s<=b,"invalid placement")
    require((chosen==eft and f==t and s==b) or
            (chosen!=eft and (t,eft)<(f,chosen) and s<b),"tie order")
    if method in GRID[:3]:
        require(s==f and chosen==eft,"changed EFT rule")


def audit(path,design,runs):
    events=iter(blocks(path/"trace.txt.gz"))
    choices=iter(records(path,"choices"))
    distinct=steps=0
    per_method=[]
    for c,raw in blocks(path/"dag.txt.gz"):
        g=_graph(raw,design[c])
        tasks,edges,ps,_=g
        feasible=[{p for p,(_,_,cap) in enumerate(ps) if cap>=mb} for _,mb in tasks]
        budget=sum(map(len,feasible))
        probes=sum(len(feasible[u])*len(feasible[v]) for u,v,k in edges)
        available={}
        rows={m:runs[c,m] for m in METHODS}
        orders={}
        require(int(rows["both"]["trials"])==budget,"8.9 trial count")
        for method,row in rows.items():
            key=row["trace"]
            if key not in available:
                name,trace=next(events)
                require(name==key==c+"."+method,"record order")
                available[key]=validate_trace(trace,g,method)
                distinct+=1
            values,assigned=available[key]
            for k,v in zip(("makespan","compute","service","wait","utilization"),values):
                val=number(row[k])
                require(v==val or (method=="strict" and k in ("service","wait","utilization")
                        and math.isclose(val,v,rel_tol=1e-12)),"replay metric "+k)
            if method in MIX:
                validate_mix(rows,method)
            if method not in GRID:
                continue
            require(int(row["trials"])==budget and int(row["probes"])==
                    (0 if method in GRID[:3] else probes),"single pass budget")
            require(int(row["delayed"])>=0 and (method.endswith("_q") or row["delayed"]=="0"),
                    "future waiting outside queue model")
            pos={}
            moves=0
            pred=0.
            for i in range(len(tasks)):
                r=next(choices)
                x=int(r["task"])
                require((r["case"],r["method"],int(r["step"]))==(c,method,i)
                        and 0<=x<len(tasks) and x not in pos,"placement permutation")
                pos[x]=i
                validate_step(r,method,assigned[x],feasible[x])
                moves+=r["eft"]!=r["chosen"]
                pred=max(pred,number(r["chosen_s"]))
                steps+=1
            require(all(pos[u]<pos[v] for u,v,k in edges) and pred==number(row["predicted"]),
                    "invalid order or planned maximum")
            j=GRID.index(method)%3
            require(orders.setdefault(j,pos)==pos,"order changed in ablation")
            per_method.append(dict(case=c,method=method,moved=moves,tasks=len(tasks),
                                   single_processor=int(len(set(assigned))==1)))
    require(next(events,None) is None and next(choices,None) is None,"extra records")
    print(distinct,"distinct traces",steps,"step choices")
    return per_method


def time_check(rows,design):
    counts=Counter()
    seen=set()
    for r in rows:
        key=r["case"],r["a"],r["b"],r["phase"]
        i=int(r["round"])
        require(key[0] in design and key[1:3] in TIMED and key[-1] in ("1","2") and
                int(r["a_ns"])>0 and int(r["b_ns"])>0 and 0<=i<4 and (key,i) not in seen,
                "invalid clock row")
        seen.add((key,i))
        counts[key,r["order"]]+=1
    require(counts==Counter({((c,a,b,p),o):2 for c in design for a,b in TIMED
                             for p in ("1","2") for o in ("AB","BA")}),"unbalanced order")


def verify(path=DATA):
    verify_lock(path)
    meta=json.loads((path/"run.json").read_bytes())
    require(meta["commit"]==FROZEN and meta["lock"]==digest(LOCK) and meta["manifest"]==digest(CAT),
            "wrong freeze")
    files=[f if f=="design.csv" else f+".gz" for f in ART]
    require(meta["files"]=={f:digest(path/f) for f in files},"damaged evidence")
    design={r["case"]:r for r in read(CAT)}
    raw=list(records(path,"runs"))
    runs={(r["case"],r["method"]):r for r in raw}
    require(len(raw)==len(runs) and set(runs)=={(c,m) for c in design for m in METHODS},"missing run")
    detail=audit(path,design,runs)
    times=[r for phase in "12" for r in records(path,"time"+phase)]
    time_check(times,design)
    print(len(design),"configs",len(runs),"runs",len(times),"timing pairs")
    return design,runs,detail,times


if __name__=="__main__":
    verify()
