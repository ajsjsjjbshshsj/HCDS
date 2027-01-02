"""Recompute each enabled check from static plan records and the earlier incumbent."""
from dev816 import forks, join, seal
from study816 import require
from verify813 import BUDGET, VISIT, ROUNDS, limits, up, number
from check814 import propagate, witness
from check815 import certificates, cutoff, prefix

GRID="j0s0 j1s0 jas0 j0s1 j1s1 jas1 j0sa j1sa adaptive".split()
FIXED=["probe","probe_join","probe_seal","exact"]
METHODS=["repair_all","repair_stop"]+FIXED+["once"]+GRID


def validate_gate(row,enabled_j,enabled_s,reached,count,inspected):
    fields=("branches","join","eligible_s","seal","inspected")
    require(tuple(int(row[k]) for k in fields)==(count,enabled_j,reached,enabled_s,inspected),
            "activation drift")


def check_case(c,g,rows,logs,proofs,bank,graphs,channels,assignments,feasible,gates,passes):
    tasks,edges,ps,_=g
    children=[[] for _ in tasks]
    for u,v,k in edges:
        children[u].append(v)
    fastest=[min(tasks[v][0]/ps[p][1] for p in feasible[v]) for v in range(len(tasks))]
    series={m:list(certificates(graphs[m],channels[m])) for m in VISIT}
    values={"serial":[bank["serial"][1]]}
    for m in ROUNDS[:-1]:
        steps=series[m]
        values[m]=[x[0] for x in steps]
        for i,v in enumerate(propagate(graphs[m],channels[m])):
            recorded=next(passes)
            require((recorded["case"],recorded["round"],int(recorded["pass"]))==(c,m,i)
                    and v==(float(recorded["end"]),int(recorded["drops"]),int(recorded["dirty"]))
                    and v[0]==steps[i][0],"incorrect propagation")
        final=number(rows[m]["makespan"])
        require(i+1==len(steps) and steps[-1][0]==final and
                all(x[2]<=final for x in steps[:-1]),"invalid relaxed bound")
    count=forks(edges)
    cache={}
    for mode in METHODS:
        once=mode=="once"
        parts=logs[mode]
        def score(m):
            a=values[m]
            return a[min(1,len(a)-1) if once else -1]
        base=min(ROUNDS,key=score)
        require(rows[mode]["pick"]==base and all(rows[mode][k]==rows[base][k] for k in (
            "trace","predicted","makespan","compute","service","wait","utilization")),"decision drift")
        require(all(int(rows[mode][k])==sum(int(parts[m][k]) for m in ROUNDS) for k in BUDGET),"budget")
        require(parts["serial"]==dict(logs["repair_stop"]["serial"],engine=mode),"single plan")
        require(all(float(x)==0 for f,x in proofs[mode]["serial"].items()
                    if f not in ("case","engine","round")),"serial evidence")
        inc=bank["serial"][1]
        require(parts["serial"]["score"]==rows["serial"]["makespan"],"serial score")
        if mode in GRID:
            for m in ROUNDS[:-1]:
                row=gates[mode][m]
                level=int(row["join"])+2*int(row["seal"])
                ref=FIXED[level]
                require(parts[m]==dict(logs[ref][m],engine=mode)
                        and proofs[mode][m]==dict(proofs[ref][m],engine=mode),"fixed corner mismatch")

        for m in VISIT:
            r=parts[m]
            b=proofs[mode][m]
            require(number(r["incumbent"])==inc and r["certified"]=="1","upper bound")
            if mode in ("repair_all","repair_stop"):
                inc=witness(r,b,inc,mode,bank[m],graphs[m],channels[m],assignments[m],
                            values[m],children,fastest,feasible)
                continue
            if mode in GRID:
                j,s=GRID.index(mode)%3,GRID.index(mode)//3
                use_j=join(len(tasks),count,inc,bank["serial"][1]) if j==2 else bool(j)
            else:
                use_j=mode in ("probe_join","exact","once")
            order=bank[m][0]
            key=m,inc,use_j
            if key not in cache:
                d=limits(order,children,fastest,inc)
                cache[key]=prefix(order,graphs[m],channels[m],assignments[m],d,inc,use_j)
            n,v,code,peak,t,limit,path,volume,slot,fan=cache[key]
            if mode in GRID:
                reached=code==0
                inspect=0
                if reached and s==2:
                    use_s,inspect=seal(channels[m],peak,inc)
                else:
                    use_s=reached and s==1
                validate_gate(gates[mode][m],use_j,use_s,reached,count if j==2 else 0,inspect)
            else:
                use_s=mode in ("exact","probe_seal")
            steps=series[m]
            cost=steps[min(1,len(steps)-1) if once else -1][0]
            sweeps=checks=0
            tau=lower=0.
            if not code:
                code,sweeps,checks,tau,lower=cutoff(steps,inc,use_s,once)
            require((n,v,code)==tuple(int(r[k]) for k in ("tasks","last","stop")) and
                    (peak,t,limit)==tuple(number(r[k]) for k in ("planned","finish","limit")),"wrong stop")
            require((path,volume,slot,fan,sweeps,checks,tau,lower)==tuple(number(b[k]) for k in (
                "path","load","slot","fan","sweeps","checks","watermark","lower")),"changed evidence")
            require((int(b["early"])>=0 and int(b["saturated"])>=0),"probe counts")
            visited=list(order)[:n]
            trials,q,e=(int(r[k]) for k in BUDGET)
            require(n<=trials and trials+e==sum(len(feasible[x]) for x in visited),"trial accounting")
            require(0<=q<=sum(len(feasible[x])*sum(len(feasible[y]) for y in children[x])
                              for x in visited) and (m.endswith("_q") or not q),"probe accounting")
            if code:
                require(cost>inc and float(r["risk"])==number(r["score"])==0,"unsafe stop")
            else:
                require(number(r["score"])==cost and float(r["risk"])==cost-peak,"score drift")
                inc=min(inc,cost)
        winner=rows[mode]["pick"]
        require(parts[winner]["stop"]=="0" and number(parts[winner]["score"])==inc,"excluded winner")
