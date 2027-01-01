"""Recover one realised critical chain per selected fixed-plan replay."""
from collections import defaultdict
import argparse
import math

from verify89 import DATA, CAT, records, read, blocks, take, require, HERE
from sources import csv_bytes

OUT=HERE/"tables"
MODES=("full","wide","both")


def select(runs,design):
    chosen=set()
    for family in ("general","sync","public"):
        keys=sorted(c for c,d in design.items() if d["family"]==family)
        def ratio(c):
            return float(runs[c,"both"]["makespan"])/float(runs[c,"full"]["makespan"])
        def loss(c):
            return float(runs[c,"both"]["makespan"])-float(runs[c,"full"]["makespan"])
        chosen.update((min(keys,key=ratio),max(keys,key=ratio),max(keys,key=loss)))
    return chosen


def chain(trace,edges):
    # Nodes are task executions or individual hops. Backtrack tight predecessors
    # through both resource calendars and DAG edges. A tie admits multiple paths.
    times={}
    prev={}
    inputs=defaultdict(list)
    slots=[]
    while trace and trace[0][0]=="slot":
        slots.append(["t"+v for v in take(trace,"slot")])
    while trace and trace[0][0]=="task":
        v,p,r,s,e=take(trace,"task")
        times["t"+v]=("p"+p,float(s),float(e))
    hops=defaultdict(list)
    while trace:
        ix,a,b,k,size,n,*nodes=take(trace,"transfer")
        source="t"+a
        for i in range(int(n)):
            j,link,s,e,_,_=take(trace,"hop")
            token="h"+a+"_"+b+"_"+k+"_"+j
            times[token]=("l"+link,float(s),float(e))
            inputs[token].append(source)
            hops[link].append(token)
            source=token
        edges[a,b,k]=source
    for (a,b,k),source in edges.items():
        inputs["t"+b].append(source)
    for seq in slots+[sorted(seq,key=lambda v:times[v][1]) for seq in hops.values()]:
        prev.update(zip(seq[1:],seq))
    v=min((v for v in times if v[0]=="t"),key=lambda v:(-times[v][2],int(v[1:])))
    m=times[v][2]
    result=[]
    while v:
        resource,start,finish=times[v]
        candidates=sorted(u for u in inputs[v] if times[u][2]==start)
        cause="dependency"
        u=candidates[0] if candidates else None
        if u is None and v in prev and times[prev[v]][2]==start:
            u=prev[v]
            cause="slot" if v.startswith("t") else "link"
        if u is None:
            require(start==0,"unexplained wait")
            cause="root"
        result.append(dict(event=v,resource=resource,start=start,end=finish,cause=cause))
        v=u
    require(math.isclose(math.fsum(r["end"]-r["start"] for r in result),m),"chain length")
    return list(reversed(result))


def build():
    design={r["case"]:r for r in read(CAT)}
    runs={(r["case"],r["method"]):r for r in records(DATA,"runs")}
    selected=select(runs,design)
    aliases=defaultdict(list)
    for c in sorted(selected):
        for method in MODES:
            aliases[runs[c,method]["trace"]].append((c,method))
    graphs={}
    for case,raw in blocks(DATA/"dag.txt.gz"):
        if case in selected:
            counts=defaultdict(int)
            edges={}
            for tag,*args in raw:
                if tag=="edge":
                    a,b,_=args
                    edges[a,b,str(counts[a])]="t"+a
                    counts[a]+=1
            graphs[case]=edges
    steps=[]
    for name,trace in blocks(DATA/"trace.txt.gz"):
        if name not in aliases:
            continue
        cases=aliases.pop(name)
        path=chain(trace,graphs[cases[0][0]].copy())
        for c,m in cases:
            require(path[-1]["end"]==float(runs[c,m]["makespan"]),"end mismatch")
            steps.extend(dict(case=c,method=m,index=i,**v) for i,v in enumerate(path))
    require(not aliases,"missing selected traces")
    return steps


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--check",action="store_true")
    args=p.parse_args()
    rows=build()
    path=OUT/"critical.csv"
    if args.check:
        require(path.read_bytes().replace(b"\r\n",b"\n")==csv_bytes(rows),"critical chains changed")
    else:
        path.write_bytes(csv_bytes(rows))
    print("verified",len(rows),"events for",len({r["case"] for r in rows}),"cases")
