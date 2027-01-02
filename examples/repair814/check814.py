"""Independent audit by global key sorting, without C++ link queues."""
from collections import defaultdict
import math
from study814 import require
from verify812 import up, limits
from verify813 import VISIT, ROUNDS, BUDGET, number

ENGINES="repair_all repair_slot repair_stop floor_stop".split()
CAPS={"first_raw":0,"once_raw":1,"twice_raw":2,"once_floor":1,"twice_floor":2}


def propagate(graph,links):
    _,stamp,duration,parents,feed,slots,_=graph
    def tag(x):
        return x if isinstance(x,tuple) else (x,x,0,0)
    for _ in range(len(feed)+1):
        end={}
        revised={}
        last={}
        dirty=set()
        drops=0
        for x in sorted(stamp,key=lambda v:(stamp[v],tag(v))):
            if x in feed:
                revised[x]=end[feed[x]]
                start=revised[x]
                l=links[x]
                if l in last:
                    y=last[l]
                    if (revised[x],x)<(revised[y],y):
                        drops+=1
                        dirty.add(l)
                    start=max(start,end[y])
                last[l]=x
            else:
                start=max((end[u] for u in parents.get(x,())),default=0.)
                if x in slots:
                    start=max(start,end[slots[x]])
                revised[x]=start
            end[x]=start+duration[x]
            require(end[x]>start,"nonpositive duration")
        yield max(end.values()),drops,len(dirty)
        if not drops:
            return
        stamp=revised
    raise ValueError("order failed to converge")


def check_passes(c,m,graph,links,stream,first,actual):
    times=[]
    for i,(value,drops,dirty) in enumerate(propagate(graph,links)):
        r=next(stream)
        require((r["case"],r["round"],int(r["pass"]))==(c,m,i),"pass index")
        require((number(r["end"]),int(r["drops"]),int(r["dirty"]))==(value,drops,dirty),"wrong propagation")
        if i==0:
            require(first[:2]==(value,drops),"initial order changed")
        times.append(value)
    require(times[-1]==actual,"projection differs from replay")
    return times


def pick(bank,values,mode):
    def score(m):
        raw=values[m][min(CAPS.get(mode,len(values[m])),len(values[m])-1)]
        return max(raw,bank[m][1]) if "floor" in mode else raw
    return min(ROUNDS,key=score)


def charge(old,span,b):
    gap=math.ulp(b)
    if span<=gap:
        return old
    lower=math.nextafter(span-gap,0.)
    return max(old,math.nextafter(old+lower,0.))


def witness(r,proof,inc,mode,plan,graph,links,assigned,values,children,fastest,feasible):
    order,p,_,_=plan
    floor=mode=="floor_stop"
    bounded=mode=="repair_stop"
    require(number(r["incumbent"])==inc and r["certified"]=="1","threshold")
    d=limits(order,children,fastest,inc) if floor or bounded else [inc]*len(order)
    _,_,duration,parents,feed,_,_=graph
    transfers=defaultdict(list)
    for h in links:
        transfers[h[1]].append(h)
    load=defaultdict(float)
    end={}
    peak=volume=relaxed=0.
    positions=probes=code=0
    for i,(v,t) in enumerate(order.items(),1):
        peak=max(peak,t)
        positions+=len(feasible[v])
        if r["round"].endswith("_q"):
            probes+=len(feasible[v])*sum(len(feasible[w]) for w in children[v])
        if bounded:
            for h in transfers[v]:
                end[h]=end[feed[h]]+duration[h]
                key="link",links[h]
                load[key]=charge(load[key],duration[h],inc)
                volume=max(volume,load[key])
            relaxed=end[v]=max((end[x] for x in parents.get(v,())),default=0.)+duration[v]
            key="cpu",assigned[v]
            load[key]=charge(load[key],duration[v],inc)
            volume=max(volume,load[key])
        if i==len(order):
            continue
        if floor:
            code=1 if peak>up(inc) else 2 if t>up(d[v]) else 0
        if bounded:
            code=3 if volume>up(inc) else 4 if relaxed>up(d[v]) else 0
        if code:
            break
    require((i,v,code)==tuple(int(r[k]) for k in ("tasks","last","stop")) and
            (peak,t,d[v])==tuple(number(r[k]) for k in ("planned","finish","limit")),"first stopping witness")
    trials,q,e=(int(r[k]) for k in BUDGET)
    require(i<=trials<=positions and trials+e==positions and 0<=q<=probes and
            (mode!="repair_all" or (not e and q==probes)),"trial accounting")
    require((number(proof["path"]),number(proof["load"]),int(proof["sweeps"]))==
            (relaxed,volume,0 if code else len(values)),"wrong path or volume")
    score=max(p,values[-1]) if floor else values[-1]
    if code:
        require(score>inc and number(r["score"])==float(r["risk"])==0,"unsafe cutoff")
        return inc
    require(number(r["score"])==score and float(r["risk"])==score-p,"repaired objective")
    return min(inc,score)


def check_repair(c,g,rows,logs,proofs,bank,graphs,channels,assignments,table,passes,feasible):
    times={m:check_passes(c,m,graphs[m],channels[m],passes,table["complete"][m],
                         float(rows[m]["makespan"])) for m in ROUNDS[:-1]}
    times["serial"]=[bank["serial"][1]]
    tasks,edges,ps,_=g
    children=[[] for _ in tasks]
    for u,v,k in edges:
        children[u].append(v)
    fastest=[min(tasks[v][0]/ps[p][1] for p in feasible[v]) for v in range(len(tasks))]
    for mode in ENGINES+list(CAPS):
        chosen=pick(bank,times,mode)
        r=rows[mode]
        require(r["pick"]==chosen and all(r[k]==rows[chosen][k] for k in
                ("trace","predicted","makespan","compute","service","wait","utilization")),"winner drift")
        for key in BUDGET:
            require(int(r[key])==sum(int(logs.get(mode,rows)[m][key]) for m in ROUNDS),"totals")
        if mode in CAPS:
            continue
        parts=logs[mode]
        inc=bank["serial"][1]
        require(parts["serial"]==dict(logs["chain_all"]["serial"],engine=mode),"serial stats")
        require(all(float(proofs[mode]["serial"][f])==0 for f in ("path","load","sweeps")),"serial bounds")
        for m in VISIT:
            inc=witness(parts[m],proofs[mode][m],inc,mode,bank[m],graphs[m],channels[m],
                        assignments[m],times[m],children,fastest,feasible)
        require(parts[chosen]["stop"]=="0" and number(parts[chosen]["score"])==inc,"winner cutoff")
