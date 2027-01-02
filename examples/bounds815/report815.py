"""Rebuild paired timings, makespans, host costs and all stopping counts."""
import argparse
from collections import defaultdict
from math import exp, fsum, log
from statistics import median
from random import Random
from verify815 import DATA, HERE, verify, records, ROUNDS, METHODS, TIMED, VARIANTS
from report89 import quantile
from inputs811 import csv_bytes, require

OUT=HERE/"tables"
MAIN={"repair_stop","once","off","join_seal","probe_seal","probe_join"}
SWITCHES=[(label,VARIANTS[i],VARIANTS[i+bit]) for label,bit in zip("PJS",(1,2,4))
          for i in range(8) if not (i&bit)]


def layers(design):
    out=defaultdict(list)
    for c,r in design.items():
        out[r["family"],r["network"]].append(c)
        out[r["family"],"all"].append(c)
    return out


def mean(xs):
    return fsum(xs)/len(xs)


def interval(grouped,formal):
    x=[mean(grouped[k]) for k in sorted(grouped)]
    transform=exp
    result=transform(mean(x))
    if not formal:
        return result,"","","",""
    rng=Random(815701)
    samples=sorted(transform(mean(rng.choices(x,k=len(x)))) for _ in range(20000))
    return result,*(quantile(samples,q) for q in (.025,.975,.05/48,1-.05/48))


def contrast(design,ids,layer,metric,ref,target,values,phase="both"):
    family,net=layer
    formal=(family in ("general","sync") and net in ("all","rack") and phase=="both"
            and metric=="T" and ref in MAIN and target=="exact")
    grouped=defaultdict(list)
    losses={}
    delta={}
    for c in sorted(ids):
        x,y=values[c,ref],values[c,target]
        grouped[design[c]["group"]].append(log(x/y))
        delta[c]=y-x
        losses[c]=y/x-1
    effect,lo,hi,adjlo,adjhi=interval(grouped,formal)
    worst=max(losses,key=losses.get)
    absolute=max(delta,key=delta.get)
    typical=median
    return dict(layer=family,network=net,metric=metric,phase=phase,ref=ref,target=target,
                n=len(ids),groups=len(grouped),a=typical([values[c,ref] for c in ids]),
                b=typical([values[c,target] for c in ids]),effect=effect,
                reduction=1-1/effect,lo=lo,hi=hi,adjlo=adjlo,adjhi=adjhi,
                support=int(adjlo>1) if formal else "",
                wins=sum(d<0 for d in delta.values()),ties=sum(d==0 for d in delta.values()),
                losses=sum(d>0 for d in delta.values()),p95=quantile(sorted(losses.values()),.95),
                worst=worst,max_loss=losses[worst],absolute=absolute,max_delta=delta[absolute],
                best=min(losses,key=losses.get))


def clocks(times,phase):
    raw=defaultdict(list)
    for r in times:
        if phase=="both" or r["phase"]==phase:
            raw[r["case"],r["method"]].append(int(r["ns"]))
    return {key:median(v)/1000 for key,v in raw.items()}



def work(groups,logs):
    steps={(r["case"],r["engine"],r["round"]):r for r in logs}
    proofs={(r["case"],r["engine"],r["round"]):r for t in ("bounds","certificates")
            for r in records(DATA,t)}
    coverage=[]
    changes=[]
    for (f,net),ids in groups.items():
        by_mode={}
        for method in TIMED:
            items=[(c,method,m) for c in ids for m in ROUNDS[:-1]]
            detail=[steps[k] for k in items]
            cert=[proofs[k] for k in items]
            work={k:sum(int(r[k]) for r in detail) for k in ("tasks","trials","probes","excluded")}
            for k in ("sweeps","checks","early","saturated"):
                work[k]=sum(int(r.get(k,0)) for r in cert)
            for j in (0,3,4,5):
                work["stop"+str(j)]=sum(r["stop"]==str(j) for r in detail)
            require(sum(work["stop"+str(j)] for j in (0,3,4,5))==len(items),"unclassified stop")
            coverage.append(dict(layer=f,network=net,method=method,n=len(ids),rounds=len(items),**work))
            by_mode[method]=work
        for flag,a,b in SWITCHES:
            pairs=[(steps[c,a,m],steps[c,b,m]) for c in ids for m in ROUNDS[:-1]]
            gains={k:by_mode[a][k]-by_mode[b][k] for k in ("tasks","trials","probes","sweeps")}
            changes.append(dict(layer=f,network=net,flag=flag,ref=a,target=b,
                added=sum(x["stop"]=="0" and y["stop"]!="0" for x,y in pairs),
                earlier=sum(x["stop"]!="0" and int(x["tasks"])>int(y["tasks"]) for x,y in pairs),
                replaced=sum(x["stop"]=="5" and y["stop"] in ("3","4") for x,y in pairs),
                **gains))
    return coverage,changes


def decisions(design,runs,m,t):
    capped=defaultdict(list)
    for row in records(DATA,"passes"):
        capped[row["case"],row["round"]].append(float(row["end"]))
    for c,r in design.items():
        pick={a:runs[c,a]["pick"] for a in ("repair_all","repair_stop","once_raw","once","exact")}
        require(pick["exact"]==min(ROUNDS,key=lambda k:m[c,k]),"missed minimum")
        seq=capped[c,pick["once"]] or [m[c,"serial"]]
        yield dict(case=c,layer=r["family"],network=r["network"],group=r["group"],**pick,
                   actual=m[c,"exact"],once_actual=m[c,"once"],gap=m[c,"once"]-m[c,"exact"],
                   once_score=seq[min(1,len(seq)-1)],**{a+"_us":t[c,a] for a in TIMED})


def sensitivity(design,times,by_phase):
    """Descriptive checks for cases where the median crosses two different speed regimes."""
    blocks=defaultdict(dict)
    for r in times:
        key=r["phase"],r["pair"],r["reverse"]
        blocks[r["case"],r["method"]][key]=int(r["ns"])
    for c,row in design.items():
        for ref in ("repair_stop","once","off"):
            old=blocks[c,ref]
            new=blocks[c,"exact"]
            ratios=[new[k]/old[k]-1 for k in old]
            yield dict(case=c,layer=row["family"],network=row["network"],ref=ref,
                       **{f"{label}_{phase}_us":v[c,name] for phase,v in by_phase.items()
                          for label,name in (("ref",ref),("exact","exact"))},
                       **{"loss_"+phase:v[c,"exact"]/v[c,ref]-1 for phase,v in by_phase.items()},
                       paired_loss=median(ratios),faster=sum(x<0 for x in ratios))


def build():
    design,runs,logs,times=verify()
    groups=layers(design)
    m={k:float(v["makespan"]) for k,v in runs.items()}
    effects=[]
    costs=[]
    by_phase={q:clocks(times,q) for q in ("both","1","2")}
    pairs=[(k,"exact") for k in TIMED if k!="exact"]
    pairs+=[(a,b) for _,a,b in SWITCHES if b!="exact"]+[("repair_stop","once"),("repair_stop","off")]
    for layer,ids in groups.items():
        for a in METHODS:
            if a!="exact":
                effects.append(contrast(design,ids,layer,"M",a,"exact",m))
        for phase,v in by_phase.items():
            for a,b in pairs:
                costs.append(contrast(design,ids,layer,"T",a,b,v,phase))
    require(sum(r["support"]!="" for r in effects+costs)==24,"formal comparisons")
    coverage,changes=work(groups,logs)
    return {"effects":effects,"timing":costs,"coverage":coverage,"changes":changes,
            "decisions":list(decisions(design,runs,m,by_phase["both"])),
            "sensitivity":list(sensitivity(design,times,by_phase))}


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
