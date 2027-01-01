"""Independent checks on the 8.9 archives, with no planning or policy choices."""
from collections import Counter, defaultdict
import csv
import gzip
import json
import math

from study89 import ART, CAT, HERE, LOCK, digest, verify_lock, read, require
from check_replay87 import blocks, take, number, _graph, _transfers

FROZEN = "f3b43530f9180400251f78e7d4c41465b59f6cea"
METHODS = "full fcfs strict heft cpop peft noqueue ca_topo x j joint risk wide_x wide_j wide both".split()
SCORES = METHODS[8:]
TIMED = [("joint","risk"),("wide","both"),("joint","wide"),("full","both"),("full","joint")]
DATA = HERE/"archive"


def records(folder,name):
    with gzip.open(folder/(name+".csv.gz"),"rt",encoding="ascii",newline="") as f:
        yield from csv.DictReader(f)


def strict_links(rows,tasks,remote,edges,links,ps):
    # The online FCFS head can bind *after* a producer has finished. Its
    # release is therefore not the release used by the fixed-plan checker.
    unseen=set(remote)
    busy=defaultdict(list)
    service=wait=0.
    for index in range(len(remote)):
        i,u,v,k,size,h,*nodes=take(rows,"transfer")
        key=int(u),int(v),int(k)
        require(int(i)==index and key in unseen and edges[key]==number(size),"online edge")
        unseen.remove(key)
        a,b,_=key
        path=list(map(int,nodes))
        require(path[0]==ps[tasks[a][0]][0] and path[-1]==ps[tasks[b][0]][0] and
                len(path)==1+int(h),"online path")
        t=tasks[a][-1]
        for j in range(int(h)):
            hop,idx,s,e,d,batch=take(rows,"hop")
            s,e,d=map(number,(s,e,d))
            l=int(idx)
            x,y,bw,lat=links[l]
            cost=lat+float(size)/bw
            require(int(hop)==j and int(batch)>=0 and path[j:j+2]==[x,y] and s>=t and
                    e==s+cost and (s-t==d if j else d<=s-t),"online hop")
            busy[l].append((s,e))
            t=e
            wait+=d
            service+=cost
        require(t<=tasks[b][2],"online delivery")
    for spans in busy.values():
        seq=sorted(spans)
        require(all(a[1]<=b[0] for a,b in zip(seq,seq[1:])),"online link overlap")
    return service,wait


def validate_trace(rows,graph,kind):
    work,edges,ps,links=graph
    fixed=kind not in ("strict","fcfs")
    slots=[list(map(int,take(rows,"slot"))) for _ in ps] if fixed else [[] for _ in ps]
    tasks={}
    compute=0.
    for i,(mi,mb) in enumerate(work):
        v,p,ready,start,end=take(rows,"task")
        p=int(p)
        ready,start,end=map(number,(ready,start,end))
        require(int(v)==i and 0<=p<len(ps) and mb<=ps[p][2] and ready<=start<end and
                end==start+mi/ps[p][1],"invalid task")
        tasks[i]=(p,ready,start,end)
        compute+=end-start
        if not fixed:
            slots[p].append(i)
    require(sorted(v for row in slots for v in row)==list(range(len(work))),"slot permutation")
    for q,row in enumerate(slots):
        before=0
        if not fixed:
            row.sort(key=lambda t:tasks[t][2])
        for v in row:
            cpu,ready,start,finish=tasks[v]
            require(cpu==q and start>=before and (not fixed or start==max(before,ready)),
                    "invalid slot execution")
            before=finish
    require(all(tasks[a][3]<=tasks[b][2] for a,b,k in edges),"precedence inversion")
    remote=[k for k,size in edges.items() if size and tasks[k[0]][0]!=tasks[k[1]][0]]
    if kind=="strict":
        service,wait=strict_links(rows,tasks,remote,edges,links,ps)
    else:
        service,wait,_=_transfers(rows,remote,tasks,ps,links,edges,{},True)
    require(not rows,"unconsumed trace")
    m=max(t[-1] for t in tasks.values())
    return (m,compute,service,wait,service/(m*len(links))),[t[0] for t in tasks.values()]


def verify_traces(path,design,runs):
    traces=iter(blocks(path/"trace.txt.gz"))
    count=0
    seen=set()
    for case,rows in blocks(path/"dag.txt.gz"):
        graph=_graph(rows,design[case])
        cache={}
        for mode in METHODS:
            r=runs[case,mode]
            ident=r["trace"]
            if ident not in cache:
                key,stream=next(traces)
                require(ident==case+"."+mode==key,"replay identity")
                cache[ident]=validate_trace(stream,graph,mode)
                count+=1
            values,assignment=cache[ident]
            for field,value in zip(("makespan","compute","service","wait","utilization"),values):
                stored=number(r[field])
                require(stored==value or (mode=="strict" and field in ("service","wait","utilization")
                                         and math.isclose(stored,value,rel_tol=1e-12)),field+" drift")
            if mode in SCORES:
                require(int(r["trials"])==int(runs[case,"full"]["trials"]),"trial budget")
                require(bool(r["first"])==(assignment!=cache[case+".full"][1]),"first divergence")
        seen.add(case)
    require(seen==set(design) and next(traces,None) is None,"incomplete replays")
    return count


def decision(row):
    mode=row["method"]
    require(mode in SCORES+["prefix"] and row["keep"]!=row["move"],"bad pair")
    for i in "01":
        x,j,q,r,s=(number(row[k+i]) for k in "xjqrs")
        require(max(x,j)<=q and (int(row["pinned"])>0 or not r),"invalid projection")
        if mode not in ("both","risk","prefix"):
            require(not r and not int(row["pinned"]),"leaked risk term")
        want=x if mode in ("x","wide_x") else j if mode in ("j","wide_j") else max(q,r)
        require(want==s,"score mismatch")
    require(int(row["moved"])==int(float(row["s1"])<float(row["s0"])),"tie/move error")


def verify_decisions(path,design,runs):
    group=defaultdict(list)
    shadow={}
    for row in records(path,"decisions"):
        decision(row)
        case,m=row["case"],row["method"]
        require(case in design,"unknown case")
        if m=="prefix":
            key=case,row["x"]
            require(key not in shadow,"duplicate prefix")
            shadow[key]=row
        else:
            group[case,m].append(row)
    for case in design:
        for mode in SCORES:
            rows=group[case,mode]
            r=runs[case,mode]
            require(int(r["compared"])==len(rows) and
                    int(r["moved"])==sum(int(d["moved"]) for d in rows) and
                    int(r["extended"])==sum(int(d["extended"]) for d in rows) and
                    int(r["ties"])==sum(float(d["s0"])==float(d["s1"]) for d in rows)
                    and int(r["projections"])==2*(len(rows)+int(r["rejected"])),"policy counts")
            require(int(r["projections"])<=2*int(design[case]["tasks"]),"projection budget")
            require(next((d["x"] for d in rows if d["moved"]=="1"),"")==r["first"],"wrong first move")
            for d in rows:
                ref=shadow[case,d["x"]]
                require(all(d[f]==ref[f] for f in "x j keep move extended x0 x1 j0 j1 q0 q1".split()),
                        "different common-prefix trial")
                if mode in ("risk","both"):
                    require(all(d[f]==ref[f] for f in ("r0","r1","pinned")),"different risk")
                if d["moved"]=="1":
                    break
    prefix=list(records(path,"prefix"))
    for r in prefix:
        d=shadow.pop((r["case"],r["x"]))
        require(d["j"]==r["j"] and d["extended"]==r["extended"] and
                d["moved"]==r["risk"] and r["keep_m"]==runs[r["case"],"full"]["makespan"],
                "intervention drift")
        for col,k in (("joint","q"),("x_only","x"),("j_only","j")):
            require(int(r[col])==int(float(d[k+"1"])<float(d[k+"0"])),"wrong shadow choice")
        require(bool(r["move_m"])==(r["risk"]=="1" or r["joint"]=="1"),"intervention coverage")
    require(not shadow,"missing intervention")
    return prefix


def verify_times(rows,design):
    counts=Counter()
    rounds=set()
    for r in rows:
        k=(r["case"],r["a"],r["b"],r["phase"])
        require(k[0] in design and k[1:3] in TIMED and k[3] in ("1","2") and
                int(r["a_ns"])>0 and int(r["b_ns"])>0 and int(r["round"]) in range(4),
                "bad measurement")
        require((k,r["round"]) not in rounds,"duplicate measurement")
        rounds.add((k,r["round"]))
        counts[k,r["order"]]+=1
    require(counts==Counter({((c,a,b,p),o):2 for c in design for a,b in TIMED
                             for p in ("1","2") for o in ("AB","BA")}),"unbalanced order")


def verify(path=DATA):
    verify_lock(path)
    meta=json.loads((path/"run.json").read_bytes())
    require(meta["commit"]==FROZEN and meta["lock"]==digest(LOCK) and
            meta["manifest"]==digest(CAT),"unfrozen run")
    files=[k if k=="design.csv" else k+".gz" for k in ART]
    require(meta["files"]=={f:digest(path/f) for f in files},"archive drift")
    design={r["case"]:r for r in read(CAT)}
    raw=list(records(path,"runs"))
    runs={(r["case"],r["method"]):r for r in raw}
    require(len(raw)==len(runs) and set(runs)=={(c,m) for c in design for m in METHODS},"runs")
    count=verify_traces(path,design,runs)
    prefix=verify_decisions(path,design,runs)
    times=[r for p in ("1","2") for r in records(path,"time"+p)]
    verify_times(times,design)
    print(len(design),"cases",len(runs),"runs",count,"distinct traces",len(prefix),"prefix pairs",
          len(times),"paired timings")
    return design,runs,prefix,times


if __name__=="__main__":
    verify()
