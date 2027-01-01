"""Replay audit, choice accounting and prospective planning-margin checks."""
import sys
import math
import json
from study811 import (ART, LOCK, HERE, CAT, digest, verify_lock, read, require, blocks, _graph)

sys.path.insert(0,str(HERE.parent/"placement89"))
from verify89 import records, validate_trace
from check_replay87 import number

DATA=HERE/"archive"
FROZEN="c3c7b8c88cce2a27cd12ed60a7b7e19104994355"
ROUNDS="full ca_topo wave rank_q topo_q wave_q serial".split()
VISIT="serial full rank_q wave_q topo_q ca_topo".split()
ENGINES="plain cache cut fast".split()
MIX="open6 guard6 fixed5 dynamic5 dynamic6 fixed_s open_s flat_s".split()+ENGINES
METHODS="fcfs strict heft cpop noqueue peft serial joint both".split()+ROUNDS[:-1]+MIX
TIMED=["full","guard6"]+ENGINES
BUDGET=("trials","probes","excluded")
PLAN=("planned","exposure","service","margin","score")


def choose(bank,mode):
    pool=[m for m in ROUNDS if (m!="wave" or mode in ("open6","guard6","dynamic6"))
          and (m!="serial" or mode.endswith("_s") or mode in ENGINES)]
    def objective(m):
        r=bank[m]
        p=number(r["planned"])
        if m in ("serial","full") or mode in ("open6","open_s","guard6"):
            return p
        if mode in ("fixed5","fixed_s","flat_s"):
            return p*(1.05 if mode=="flat_s" else 1.20)
        return number(r["score"])
    win=min(pool,key=objective)
    if mode=="guard6" and not 1.20*objective(win)<objective("full"):
        win="full"
    return win,pool


def validate_rounds(logs,rows,n,budget,probes):
    bank=logs["bank"]
    for m,r in bank.items():
        p,x,h,mu,s=map(number,(r[k] for k in PLAN))
        require(0<p and 0<=x<=h and (m not in ("serial","full") or h==0)
                and mu==.20*(x/(p+h)) and s==p*(1+mu),"invalid pressure")
        require(r["planned"]==rows[m]["predicted"] and int(r["tasks"])==n
                and r["stopped"]==r["certified"]==r["incumbent"]=="0","bank drift")
        expected=[budget if m!="serial" else 0,probes if m.endswith("_q") else 0,0]
        for rec in (r,rows[m]):
            require([int(rec[k]) for k in BUDGET]==expected,"single pass budget")
    cert=logs["plain"]["full"]["certified"]
    for engine in ENGINES:
        best=math.inf
        for m in VISIT:
            r=logs[engine][m]
            other=logs["cut" if engine in ("fast","cut") else "plain"][m]
            require(all(r[k]==other[k] for k in r if k!="engine"),"cache drift")
            require(cert in ("0","1") and r["certified"]==cert and
                    number(r["incumbent"])==(0 if m=="serial" else best),"incumbent")
            cut=engine in ("cut","fast") and cert=="1"
            t,q,e=[int(r[k]) for k in BUDGET]
            b=bank[m]
            limit=int(b["trials"])
            require(0<=e<=t+e<=limit and 0<=q<=int(b["probes"]) and
                    (cut or (not e and q==int(b["probes"]))),"screening counts")
            if r["stopped"]=="1":
                require(cut and 0<int(r["tasks"])<n and t+e<limit and
                        math.nextafter(best,math.inf)<number(r["planned"])<=number(b["planned"])
                        and all(r[k]=="0" for k in PLAN[1:]),"unsafe stop")
            else:
                require(r["stopped"]=="0" and int(r["tasks"])==n and t+e==limit
                        and all(r[k]==b[k] for k in PLAN),"completed round")
                best=min(best,number(r["score"]))
    for mode in MIX:
        win,pool=choose(bank,mode)
        row=rows[mode]
        require(row["pick"]==win,"wrong planned winner")
        for k in ("trace","predicted","makespan","compute","service","wait","utilization"):
            require(row[k]==rows[win][k],"selected output drift")
        used=logs.get(mode,bank)
        require(used[win]["stopped"]=="0","incomplete winner")
        for k in BUDGET:
            require(int(row[k])==sum(int(used[m][k]) for m in pool),"aggregate budget")


def serial_check(trace,tasks,ps):
    # Same topological sequence for every processor. Reproduce left-to-right
    # binary64 summation, including the tie break, without a simulator.
    slots=[[int(x) for x in row[1:]] for row in trace if row[0]=="slot"]
    order=[x for seq in slots for x in seq]
    require(len(slots)==len(ps) and sum(bool(s) for s in slots)==1
            and sorted(order)==list(range(len(tasks))),"serial slot order")
    times=[]
    for i,(_,speed,cap) in enumerate(ps):
        if all(memory<=cap for _,memory in tasks):
            total=0.
            for x in order:
                total+=tasks[x][0]/speed
            times.append((total,i))
    require(times and slots[min(times)[1]],"serial processor")


def audit(path,design,runs):
    events=iter(blocks(path/"trace.txt.gz"))
    rounds=iter(records(path,"rounds"))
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
        logs={}
        for engine in ["bank"]+ENGINES:
            logs[engine]={}
            for m in ROUNDS:
                if m=="wave" and engine!="bank":
                    continue
                r=next(rounds)
                require((r["case"],r["engine"],r["round"])==(c,engine,m),"round order")
                logs[engine][m]=r
                details.append(r)
        validate_rounds(logs,rows,len(tasks),budget,probes)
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
