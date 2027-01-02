"""Reconstruct cutoffs from the six independent plans and the original scores."""
from bisect import bisect_left, insort
from collections import defaultdict
import math

from study815 import require
from check814 import charge
from verify813 import BUDGET, VISIT, ROUNDS, limits, up, number

VARIANTS="off probe join probe_join seal probe_seal join_seal exact once".split()


def certificates(graph,channels):
    """Sort globally, rebuild the full series, and also relax all unsealed arcs."""
    _,stamp,duration,parents,feed,slots,_=graph
    label={x:(x if isinstance(x,tuple) else (x,x,0,0)) for x in stamp}
    for _ in range(len(feed)+1):
        order=sorted(stamp,key=lambda x:(stamp[x],label[x]))
        end={}
        revised={}
        last={}
        tau=math.inf
        for x in order:
            if x in feed:
                revised[x]=start=end[feed[x]]
                link=channels[x]
                if link in last:
                    y=last[link]
                    if (revised[x],x)<(revised[y],y):
                        tau=min(tau,revised[x])
                    start=max(start,end[y])
                last[link]=x
            else:
                start=max((end[y] for y in parents.get(x,())),default=0.)
                if x in slots:
                    start=max(start,end[slots[x]])
                revised[x]=start
            end[x]=start+duration[x]
        current=max(end.values())
        if not math.isfinite(tau):
            yield current,None,None
            return
        fixed={x for x in feed if revised[x]<tau}
        prefix=defaultdict(float)
        for x in fixed:
            l=channels[x]
            prefix[l]=max(prefix[l],end[x])
        lower={}
        for x in order:
            if x in fixed:
                lower[x]=end[x]
            elif x in feed:
                lower[x]=max(tau,prefix[channels[x]],lower[feed[x]])+duration[x]
            else:
                start=max((lower[y] for y in parents.get(x,())),default=0.)
                if x in slots:
                    start=max(start,lower[slots[x]])
                lower[x]=start+duration[x]
        yield current,tau,max(lower.values())
        stamp=revised
    raise ValueError("order did not stabilize")


def cutoff(series,inc,seal,once):
    checks=0
    watermark=lower=0.
    for i,(current,tau,l) in enumerate(series,1):
        if once and i==2:
            break
        if seal and tau is not None and current>up(inc):
            checks+=1
            watermark,lower=tau,l
            if l>up(inc):
                return 5,i,checks,watermark,lower
    return 0,i,checks,watermark,lower


def prefix(order,graph,links,assigned,deadline,inc,join):
    _,stamp,duration,parents,feed,_,_=graph
    transfers=defaultdict(list)
    for h in links:
        transfers[h[1]].append(h)
    load=defaultdict(float)
    slots=defaultdict(list)
    path={}
    peak=volume=0.
    for i,(v,t) in enumerate(order.items(),1):
        peak=max(peak,t)
        fan=slot=0.
        groups={}
        for h in transfers[v]:
            key="link",links[h]
            load[key]=charge(load[key],duration[h],inc)
            volume=max(volume,load[key])
            release=path[feed[h]]
            path[h]=release+duration[h]
            if join and h in parents[v]:
                earliest,total=groups.get(key,(math.inf,0.))
                earliest=min(earliest,release)
                total=charge(total,duration[h],inc)
                groups[key]=(earliest,total)
                fan=max(fan,math.nextafter(earliest+total,0.))
        p=assigned[v]
        if join:
            seq=slots[p]
            index=bisect_left(seq,(stamp[v],v))
            if index:
                slot=path[seq[index-1][1]]
            insort(seq,(stamp[v],v))
        load[p]=charge(load[p],duration[v],inc)
        volume=max(volume,load[p])
        path[v]=max([fan,slot]+[path[x] for x in parents.get(v,())])+duration[v]
        code=0
        if i<len(order) or join:
            code=3 if volume>up(inc) else 4 if path[v]>up(deadline[v]) else 0
        if code:
            break
    return i,v,code,peak,t,deadline[v],path[v],volume,slot,fan


def check_case(c,g,rows,logs,proofs,bank,graphs,channels,assignments,feasible):
    tasks,edges,ps,_=g
    children=[[] for _ in tasks]
    for u,v,k in edges:
        children[u].append(v)
    fastest=[min(tasks[v][0]/ps[p][1] for p in feasible[v]) for v in range(len(tasks))]
    series={m:list(certificates(graphs[m],channels[m])) for m in VISIT}
    for m,steps in series.items():
        final=number(rows[m]["makespan"])
        require(steps[-1][0]==final and all(x[2]<=final for x in steps[:-1]),"invalid relaxed bound")
    cache={}
    for j,mode in enumerate(VARIANTS):
        once=mode=="once"
        join=bool(j&2) or once
        seal=bool(j&4)
        probe=bool(j&1) or once
        parts=logs[mode]
        base="once_raw" if once else "repair_stop"
        require(all(rows[mode][k]==rows[base][k] for k in (
            "trace","pick","predicted","makespan","compute","service","wait","utilization")),"decision drift")
        require(all(int(rows[mode][k])==sum(int(parts[m][k]) for m in ROUNDS) for k in BUDGET),"budget")
        require(parts["serial"]==dict(logs["repair_stop"]["serial"],engine=mode),"single plan")
        require(all(float(x)==0 for f,x in proofs[mode]["serial"].items()
                    if f not in ("case","engine","round")),"serial evidence")
        inc=bank["serial"][1]
        for m in VISIT:
            r=parts[m]
            b=proofs[mode][m]
            require(number(r["incumbent"])==inc and r["certified"]=="1","upper bound")
            if mode=="off":
                require(r==dict(logs["repair_stop"][m],engine="off"),"disabled drift")
            order=bank[m][0]
            key=m,inc,join
            if key not in cache:
                d=limits(order,children,fastest,inc)
                cache[key]=prefix(order,graphs[m],channels[m],assignments[m],d,inc,join)
            n,v,code,peak,t,limit,path,volume,slot,fan=cache[key]
            steps=series[m]
            cost=steps[min(1,len(steps)-1) if once else -1][0]
            sweeps=checks=0
            tau=lower=0.
            if not code:
                code,sweeps,checks,tau,lower=cutoff(steps,inc,seal,once)
            require((n,v,code)==tuple(int(r[k]) for k in ("tasks","last","stop")) and
                    (peak,t,limit)==tuple(number(r[k]) for k in ("planned","finish","limit")),"wrong stop")
            require((path,volume,slot,fan,sweeps,checks,tau,lower)==tuple(number(b[k]) for k in (
                "path","load","slot","fan","sweeps","checks","watermark","lower")),"changed evidence")
            require((int(b["early"])>=0 and int(b["saturated"])>=0) and
                    (probe or b["early"]==b["saturated"]=="0"),"probe counts")
            visited=list(order)[:n]
            trials,q,e=(int(r[k]) for k in BUDGET)
            require(n<=trials and trials+e==sum(len(feasible[x]) for x in visited),"trial accounting")
            require(0<=q<=sum(len(feasible[x])*sum(len(feasible[y]) for y in children[x])
                              for x in visited) and (m.endswith("_q") or not q),"probe accounting")
            if probe and not once:
                other=logs[VARIANTS[j-1]][m]
                require(all(r[k]==other[k] for k in r if k not in ("engine","probes"))
                        and q<=int(other["probes"]),"probe-only drift")
            if code:
                require(cost>inc and float(r["risk"])==number(r["score"])==0,"unsafe stop")
            else:
                require(number(r["score"])==cost and float(r["risk"])==cost-peak,"score drift")
                inc=min(inc,cost)
        winner=rows[mode]["pick"]
        require(parts[winner]["stop"]=="0" and number(parts[winner]["score"])==inc,"excluded winner")
