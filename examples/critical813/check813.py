"""Independent longest-path reconstruction for the integral/dyadic study matrix."""
from collections import defaultdict
from study813 import require
from verify811 import ROUNDS

VIEWS=("complete","no_slot","no_link","local")
EXTRA="no_guard guard_any guard_all no_slot no_slot_bare no_link no_link_bare local local_bare".split()
CHAINS=["chain_all","chain_stop"]


def resource_graph(g,finish,assigned,hops):
    tasks,edges,ps,links=g
    duration={v:tasks[v][0]/ps[assigned[v]][1] for v in finish}
    stamp={v:finish[v]-duration[v] for v in finish}
    slots=defaultdict(list)
    channels=defaultdict(list)
    parents=defaultdict(list)
    feed={}
    for v in finish:
        slots[assigned[v]].append(v)
    for u,v,k in edges:
        parents[v].append(u)
    last={}
    hop_end={}
    for _,*args in hops:
        u,v,k,j,l=map(int,args[:5])
        x=(u,v,k,j)
        before=last.get(x[:3],u)
        feed[x]=before
        stamp[x]=finish[u] if not j else hop_end[before]
        _,_,bw,lat=links[l]
        duration[x]=lat+edges[u,v,k]/bw
        hop_end[x]=float(args[-1])
        channels[l].append(x)
        last[x[:3]]=x
    for (_,v,_),x in last.items():
        parents[v].append(x)
    def key(x):
        return stamp[x], (x,x,0,0) if isinstance(x,int) else x
    def neighbors(groups):
        prev={}
        for group in groups.values():
            seq=sorted(group,key=key)
            prev.update(zip(seq[1:],seq))
        return prev
    return sorted(stamp,key=key),stamp,duration,parents,feed,neighbors(slots),neighbors(channels)


def project(graph,view):
    order,stamp,duration,parents,feed,slots,channels=graph
    before={}
    if view!="no_slot":
        before.update(slots)
    if view!="no_link":
        before.update(channels)
    tight={}
    arrival={}
    end={}
    for x in order:
        incoming=list(parents.get(x,()))
        release=0.
        if x in before:
            incoming.append(before[x])
        if x in feed:
            if view=="local":
                release=stamp[x]
            else:
                incoming.append(feed[x])
            arrival[x]=release if view=="local" else end[feed[x]]
        t=max([release]+[end[y] for y in incoming])
        tight[x]=[y for y in incoming if end[y]==t]
        end[x]=t+duration[x]
        require(end[x]>t,"time stagnated")
    final=max(t for x,t in end.items() if x not in feed)
    chain={x for x,t in end.items() if x not in feed and t==final}
    for x in reversed(order):
        if x in chain:
            chain.update(tight[x])
    drops=[(x,y) for x,y in channels.items() if x in before and (arrival[x],x)<(arrival[y],y)]
    blocked=sum(x in before and x in chain and y in tight[x] for x,y in slots.items())
    return final,len(drops),sum(x in chain or y in chain for x,y in drops),blocked


def check_features(records,c,graphs,rows):
    table={}
    for view in VIEWS:
        table[view]={}
        for m in ROUNDS[:-1]:
            r=next(records)
            require((r["case"],r["view"],r["round"])==(c,view,m),"feature order")
            value=project(graphs[m],view)
            require(value==tuple(float(r[k]) for k in ("projected","inversions","critical","slot_edges")),
                    "projection drift "+c+" "+m+" "+view)
            if view=="complete" and value[1]==0:
                require(value[0]==float(rows[m]["makespan"]),"consistent graph mismatch")
            table[view][m]=value
        table[view]["serial"]=(float(rows["serial"]["predicted"]),0,0,0)
    return table


def decision(bank,table,method):
    view=method.removesuffix("_bare")
    b=table.get(view,table["complete"])
    score={m:max(bank[m][1],b[m][0]) for m in ROUNDS}
    k=min(ROUNDS,key=score.get)
    if method=="no_guard" or method.endswith("_bare"):
        return k
    protect=method=="guard_all" or b[k][1 if method=="guard_any" else 2]>0
    return "serial" if protect and score["serial"]<1.025*score[k] else k
