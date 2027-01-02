"""Rebuild the seven-plan selectors and cutoff witnesses independently from raw records."""
from collections import defaultdict
import json
import math

from study813 import ART, LOCK, HERE, CAT, digest, verify_lock, read, require, blocks, _graph
from verify811 import records, validate_trace, number, serial_check, ROUNDS, BUDGET

from verify812 import measure, select, limits, up
from check813 import CHAINS, EXTRA, resource_graph, check_features, decision

DATA=HERE/"archive"
FROZEN="6214e5488584f09869dc938b297d0ce2803594e7"
VISIT="full rank_q wave_q topo_q wave ca_topo".split()
ENGINES="all7 slot7 prefix7 both7 suffix7 zero7 zero_stop".split()+CHAINS
MIX="open6 guard6 fast no_wave no_single zero_s pressure7".split()+EXTRA+ENGINES
METHODS="fcfs strict heft cpop noqueue peft serial joint both".split()+ROUNDS[:-1]+MIX
TIMED="full fast all7 suffix7 zero7 zero_stop chain_all chain_stop".split()


def witness(r,inc,engine,plan,children,fastest,feasible,cost):
    order,p,risk,_=plan
    require(number(r["incumbent"])==inc,"round upper bound")
    slot=engine in ("slot7","both7","suffix7","zero_stop","chain_stop")
    tail=engine in ("suffix7","zero_stop","chain_stop")
    prefix=tail or engine in ("prefix7","both7")
    if r["certified"]=="0":
        slot=tail=prefix=False
    d=limits(order,children,fastest,inc) if tail else [inc]*len(order)
    current=0.
    positions=probes=0
    code=0
    for n,(v,t) in enumerate(order.items(),1):
        current=max(current,t)
        positions+=len(feasible[v])
        if r["round"].endswith("_q"):
            probes+=len(feasible[v])*sum(len(feasible[w]) for w in children[v])
        if n==len(order):
            continue
        if prefix and current>up(inc):
            code=1
            break
        if tail and t>up(d[v]):
            code=2
            break
    require((n,v,code)==tuple(int(r[k]) for k in ("tasks","last","stop")) and
            (current,t,d[v])==tuple(number(r[k]) for k in ("planned","finish","limit")),
            "first stopping witness")
    trials,q,e=(int(r[k]) for k in BUDGET)
    require(n<=trials<=positions and trials+e==positions and 0<=q<=probes and
            (slot or (not e and q==probes)),"trial/probe accounting")
    if code:
        require(p>inc and number(r["score"])==number(r["risk"])==0,"unsafe stop")
        return inc
    risk=0. if engine in ("zero7","zero_stop") else risk
    expected=p+.10*risk
    if engine in CHAINS:
        expected=max(p,cost)
        risk=expected-p
    require(number(r["risk"])==risk and number(r["score"])==expected,"changed objective")
    return min(inc,number(r["score"]))


def check_portfolio(rows,logs,bank,g,feasible,table):
    tasks,edges,ps,_=g
    fastest=[min(tasks[v][0]/ps[p][1] for p in feasible[v]) for v in range(len(tasks))]
    children=[[] for _ in tasks]
    for u,v,k in edges:
        children[u].append(v)
    cert=logs["all7"]["full"]["certified"]
    require(cert in ("0","1"),"invalid certificate flag")
    for engine,parts in logs.items():
        require(all(r["certified"]==cert for r in parts.values()),"certificate drift")
        local=parts["serial"]
        inc=bank["serial"][1]
        require(int(local["tasks"])==len(tasks) and number(local["planned"])==number(local["score"])==inc
                and all(local[k]=="0" for k in BUDGET+("risk","incumbent","stop","last","finish","limit")),
                "serial accounting")
        for m in VISIT:
            inc=witness(parts[m],inc,engine,bank[m],children,fastest,feasible,table["complete"][m][0])
        best=decision(bank,table,"no_guard") if engine in CHAINS else select(bank,engine)[0]
        require(parts[best]["stop"]=="0" and number(parts[best]["score"])==inc,"winner was excluded")
    for mode in MIX:
        k,pool=(decision(bank,table,mode),ROUNDS) if mode in CHAINS+EXTRA else select(bank,mode)
        r=rows[mode]
        require(r["pick"]==k and all(r[f]==rows[k][f] for f in
                ("trace","predicted","makespan","compute","service","wait","utilization")),"selected plan")
        for field in BUDGET:
            total=sum(int(logs.get(mode,rows)[m][field]) for m in pool)
            if mode!="fast":
                require(int(r[field])==total,"portfolio accounting")
        if mode=="fast":
            require(0<int(r["trials"])+int(r["excluded"])<=sum(int(rows[m]["trials"]) for m in pool)
                    and 0<=int(r["probes"])<=sum(int(rows[m]["probes"]) for m in pool),"8.11 budget")


def audit(path,design,runs):
    events=iter(blocks(path/"trace.txt.gz"))
    plans=iter(blocks(path/"plans.txt.gz"))
    rounds=iter(records(path,"rounds"))
    features=iter(records(path,"features"))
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
        bank={}
        for m in ROUNDS[:-1]:
            name,plan=next(plans)
            require(name==c+"."+m,"round label")
            record=rows[m]
            bank[m]=measure(plan,g,available[record["trace"]][1])
            graphs[m]=resource_graph(g,bank[m][0],available[record["trace"]][1],plan)
            require(bank[m][1]==number(record["predicted"]) and int(record["trials"])==budget and
                    int(record["probes"])==(probes if m.endswith("_q") else 0),"library mismatch")
        for a,b in zip(ROUNDS[:3],ROUNDS[3:6]):
            require(list(bank[a][0])==list(bank[b][0]),"order mismatch")
        one=number(rows["serial"]["predicted"])
        bank["serial"]=({},one,0.,one)
        table=check_features(features,c,graphs,rows)
        logs={}
        for engine in ENGINES:
            logs[engine]={}
            for m in ROUNDS:
                r=next(rounds)
                require((r["case"],r["engine"],r["round"])==(c,engine,m),"round order")
                logs[engine][m]=r
                details.append(r)
        check_portfolio(rows,logs,bank,g,feasible,table)
    require(next(features,None) is None,'extra features')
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
