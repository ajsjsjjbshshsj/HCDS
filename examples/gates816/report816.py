"""Rebuild matched-block estimates, activation opportunities and tails from raw records."""
import argparse
from collections import defaultdict
from math import exp, fsum, log
from random import Random
from statistics import median
from verify816 import DATA, HERE, verify, records, ROUNDS, METHODS, TIMED, GRID, ENGINES
from report89 import quantile
from inputs811 import csv_bytes, require

OUT=HERE/"tables"
MAIN=set("repair_stop exact once j1s1 j1sa j0sa jas1 jas0".split())
PHASES=("both","1","2","pooled")


def contrasts():
    pairs=[(k,"adaptive") for k in TIMED if k!="adaptive"]
    for a,b in [(0,1),(0,2),(1,2)]:
        for k in range(3):
            pairs.extend([(GRID[3*k+a],GRID[3*k+b]),(GRID[3*a+k],GRID[3*b+k])])
    pairs.extend([("repair_stop","exact"),("exact","j1s1"),("repair_stop","once")])
    pairs.extend(("j1s1",m) for m in GRID if m!="j1s1")
    return list(dict.fromkeys(pairs))


def layers(design):
    out=defaultdict(list)
    for c,r in design.items():
        out[r["family"],r["network"]].append(c)
        out[r["family"],"all"].append(c)
        out["combined","all"].append(c)
    return out


def mean(xs):
    return fsum(xs)/len(xs)


def interval(grouped,formal):
    x=[mean(grouped[k]) for k in sorted(grouped)]
    result=exp(mean(x))
    if not formal:
        return result,"","","",""
    rng=Random(816701)
    samples=sorted(exp(mean(rng.choices(x,k=len(x)))) for _ in range(20000))
    return result,*(quantile(samples,q) for q in (.025,.975,.05/64,1-.05/64))


def clocks(times):
    blocks=defaultdict(dict)
    for r in times:
        blocks[r["case"],r["method"]][r["phase"],r["pair"],r["reverse"]]=int(r["ns"])
    return {k:[v[t] for t in sorted(v)] for k,v in blocks.items()}


def pair(x,y,phase):
    require(len(x)==len(y)==8 and phase in PHASES,"clock input")
    if phase in ("1","2"):
        start=0 if phase=="1" else 4
        x,y=x[start:start+4],y[start:start+4]
    a,b=median(x)/1000,median(y)/1000
    if phase=="pooled":
        return log(median(x)/median(y)),b-a,a,b
    return median([log(u/v) for u,v in zip(x,y)]),median([v-u for u,v in zip(x,y)])/1000,a,b


def contrast(design,ids,layer,metric,ref,target,points,phase):
    family,net=layer
    formal=(family in ("general","sync") and net in ("all","rack") and phase=="both"
            and metric=="T" and ref in MAIN and target=="adaptive")
    grouped=defaultdict(list)
    losses={}
    delta={}
    for c in sorted(ids):
        z,delta[c],_,_=points[c]
        grouped[design[c]["group"]].append(z)
        losses[c]=exp(-z)-1
    effect,lo,hi,adjlo,adjhi=interval(grouped,formal)
    worst=max(losses,key=losses.get)
    absolute=max(delta,key=delta.get)
    return dict(layer=family,network=net,metric=metric,phase=phase,ref=ref,target=target,
                n=len(ids),groups=len(grouped),a=median([points[c][2] for c in ids]),
                b=median([points[c][3] for c in ids]),effect=effect,
                reduction=1-1/effect,lo=lo,hi=hi,adjlo=adjlo,adjhi=adjhi,
                support=int(adjlo>1) if formal else "",
                wins=sum(points[c][0]>0 for c in ids),ties=sum(points[c][0]==0 for c in ids),
                losses=sum(points[c][0]<0 for c in ids),p95=quantile(sorted(losses.values()),.95),
                worst=worst,max_loss=losses[worst],absolute=absolute,max_delta=delta[absolute],
                best=min(losses,key=losses.get))


def timing(design,groups,t):
    results=[]
    cases=[]
    for a,b in contrasts():
        parts={}
        for phase in PHASES:
            points={c:pair(t[c,a],t[c,b],phase) for c in design}
            parts[phase]=points
            for layer,ids in groups.items():
                results.append(contrast(design,ids,layer,"T",a,b,points,phase))
        for c,r in design.items():
            ratio={p:exp(-v[c][0])-1 for p,v in parts.items()}
            cases.append(dict(case=c,layer=r["family"],network=r["network"],ref=a,target=b,
                              ref_us=parts["both"][c][2],target_us=parts["both"][c][3],
                              delta_us=parts["both"][c][1],loss=ratio["both"],
                              first=ratio["1"],second=ratio["2"],pooled=ratio["pooled"],
                              slower_both=int(max(parts[p][c][0] for p in ("both","1","2"))<0)))
    require(sum(r["support"]!="" for r in results)==32,"formal count")
    return results,cases


def work(design,groups,logs):
    detail={(r["case"],r["engine"],r["round"]):r for r in logs}
    cert={(r["case"],r["engine"],r["round"]):r for r in records(DATA,"certificates")}
    gates={(r["case"],r["engine"],r["round"]):r for r in records(DATA,"gates")}
    coverage=[]
    changes=[]
    opportunities=[]
    for c,meta in design.items():
        for m in ROUNDS[:-1]:
            g=gates[c,"adaptive",m]
            j,s=int(g["join"]),int(g["seal"])
            plain=detail[c,"j0s0",m]
            strong=detail[c,"j1s0",m]
            consider=detail[c,"jas1",m]
            new=detail[c,"adaptive",m]
            added=plain["stop"]=="0" and strong["stop"]!="0"
            earlier=int(plain["tasks"])>int(strong["tasks"]) and plain["stop"]!="0"
            gain=int(plain["trials"])-int(strong["trials"])
            passes=int(cert[c,"jas0",m]["sweeps"])-int(cert[c,"jas1",m]["sweeps"])
            require(gain>=0 and passes>=0,"nonmonotone work")
            opportunity=int(added or earlier)
            seal_hit=int(consider["stop"]=="5")
            require((new["stop"]=="5")==bool(seal_hit and s),"lost enabled seal")
            opportunities.append(dict(case=c,layer=meta["family"],network=meta["network"],round=m,
                join=j,branches=g["branches"],tight=int(float(new["incumbent"])<=
                    0.375*float(detail[c,"adaptive","serial"]["score"])),
                j_added=int(added),j_earlier=int(earlier),j_hit=opportunity*j,j_miss=opportunity*(1-j),
                trials_saved=j*gain,trials_missed=(1-j)*gain,eligible_s=g["eligible_s"],seal=s,
                s_hit=s*seal_hit,s_miss=(1-s)*seal_hit,sweeps_saved=s*passes,sweeps_missed=(1-s)*passes,
                inspected=g["inspected"],checks=cert[c,"adaptive",m]["checks"]))
    for (f,net),ids in groups.items():
        by_mode={}
        for method in ENGINES:
            keys=[(c,method,m) for c in ids for m in ROUNDS[:-1]]
            total={k:sum(int(detail[x][k]) for x in keys) for k in ("tasks","trials","probes","excluded")}
            for k in ("sweeps","checks","early","saturated"):
                total[k]=sum(int(cert[x][k]) for x in keys)
            for k in ("join","eligible_s","seal","inspected"):
                total[k]=sum(int(gates[x][k]) for x in keys) if method in GRID else ""
            for j in (0,3,4,5):
                total["stop"+str(j)]=sum(detail[x]["stop"]==str(j) for x in keys)
            require(sum(total["stop"+str(j)] for j in (0,3,4,5))==len(keys),"unclassified stop")
            coverage.append(dict(layer=f,network=net,method=method,n=len(ids),rounds=len(keys),**total))
            by_mode[method]=total
        for a,b in contrasts():
            gains={k:by_mode[a][k]-by_mode[b][k] for k in ("tasks","trials","probes","sweeps","checks")}
            changes.append(dict(layer=f,network=net,ref=a,target=b,**gains))
    return coverage,changes,opportunities


def build():
    design,runs,logs,times=verify()
    groups=layers(design)
    m={k:float(v["makespan"]) for k,v in runs.items()}
    costs,sensitivity=timing(design,groups,clocks(times))
    effects=[]
    decisions=[]
    for a in METHODS:
        if a=="adaptive":
            continue
        points={c:(log(m[c,a]/m[c,"adaptive"]),m[c,"adaptive"]-m[c,a],m[c,a],m[c,"adaptive"])
                for c in design}
        for layer,ids in groups.items():
            effects.append(contrast(design,ids,layer,"M",a,"adaptive",points,"both"))
    for c,r in design.items():
        pick={a:runs[c,a]["pick"] for a in ("repair_all","repair_stop","exact","once","adaptive")}
        require(pick["adaptive"]==min(ROUNDS,key=lambda k:m[c,k]),"missed minimum")
        decisions.append(dict(case=c,layer=r["family"],network=r["network"],group=r["group"],**pick,
                              actual=m[c,"adaptive"],once_actual=m[c,"once"],gap=m[c,"once"]-m[c,"adaptive"]))
    coverage,changes,opportunities=work(design,groups,logs)
    return dict(effects=effects,timing=costs,coverage=coverage,changes=changes,decisions=decisions,
                opportunities=opportunities,sensitivity=sensitivity)


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--check",action="store_true")
    args=parser.parse_args()
    tables=build()
    for name,rows in tables.items():
        file=OUT/(name+".csv")
        formatted=[{k:(format(v,".10g") if isinstance(v,float) else v) for k,v in r.items()} for r in rows]
        data=csv_bytes(formatted)
        if args.check:
            require(file.read_bytes().replace(b"\r\n",b"\n")==data,"changed "+name)
        else:
            OUT.mkdir(exist_ok=True)
            file.write_bytes(data)
        print(name,len(rows),"rows")
