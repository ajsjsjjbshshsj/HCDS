"""Rebuild paired errors, makespans, host costs and all stopping counts."""
import argparse
from collections import defaultdict
from math import exp, fsum, log
from statistics import median
from random import Random
from verify814 import DATA, HERE, verify, records, ROUNDS, METHODS, TIMED
from report89 import quantile
from inputs811 import csv_bytes, require

OUT=HERE/"tables"
MAIN={"E":{"planned","first","once"},"M":{"chain_stop","zero7","floor_stop","once_raw"},
      "T":{"chain_stop","zero_stop","repair_all"}}


def layers(design):
    out=defaultdict(list)
    for c,r in design.items():
        out[r["family"],r["network"]].append(c)
    return out


def mean(xs):
    return fsum(xs)/len(xs)


def interval(grouped,ratio,formal):
    x=[mean(grouped[k]) for k in sorted(grouped)]
    transform=exp if ratio else float
    result=transform(mean(x))
    if not formal:
        return result,"","","",""
    rng=Random(814701)
    samples=sorted(transform(mean(rng.choices(x,k=len(x)))) for _ in range(20000))
    return result,*(quantile(samples,q) for q in (.025,.975,.05/40,1-.05/40))


def contrast(design,ids,layer,metric,ref,target,values,phase="both"):
    family,net=layer
    ratio=metric!="E"
    formal=(family!="skew" and net=="rack" and phase=="both" and
            ref in MAIN[metric] and target==("final" if metric=="E" else "repair_stop"))
    grouped=defaultdict(list)
    losses={}
    delta={}
    for c in sorted(ids):
        x,y=values[c,ref],values[c,target]
        grouped[design[c]["group"]].append(log(x/y) if ratio else x-y)
        delta[c]=y-x
        losses[c]=y/x-1 if ratio else y-x
    effect,lo,hi,adjlo,adjhi=interval(grouped,ratio,formal)
    worst=max(losses,key=losses.get)
    absolute=max(delta,key=delta.get)
    typical=median if ratio else mean
    return dict(layer=family,network=net,metric=metric,phase=phase,ref=ref,target=target,
                n=len(ids),groups=len(grouped),a=typical([values[c,ref] for c in ids]),
                b=typical([values[c,target] for c in ids]),effect=effect,
                reduction=1-1/effect if ratio else effect,lo=lo,hi=hi,adjlo=adjlo,adjhi=adjhi,
                support=int(adjlo>(1 if ratio else 0)) if formal else "",
                wins=sum(d<0 for d in delta.values()),ties=sum(d==0 for d in delta.values()),
                losses=sum(d>0 for d in delta.values()),p95=quantile(sorted(losses.values()),.95),
                worst=worst,max_loss=losses[worst],absolute=absolute,max_delta=delta[absolute],
                best=min(losses,key=losses.get))


def predictions(groups,runs):
    steps=defaultdict(list)
    for row in records(DATA,"passes"):
        steps[row["case"],row["round"]].append(row)
    summary=[]
    behavior=[]
    errors={}
    for (layer,net),ids in groups.items():
        keys=[(c,m) for c in ids for m in ROUNDS[:-1]]
        counts=[len(steps[k]) for k in keys]
        for k in keys:
            seq=[float(x["end"]) for x in steps[k]]
            diffs=[abs(v-seq[-1]) for v in seq]
            stalled=any(a==b and b!=seq[-1] for a,b in zip(seq,seq[1:]))
            behavior.append(dict(layer=layer,network=net,case=k[0],round=k[1],
                                 passes=len(seq),worsened=int(any(b>a for a,b in zip(diffs,diffs[1:]))),
                                 false_plateau=int(stalled),initial=seq[0],final=seq[-1],
                                 link_updates=sum(int(row["dirty"]) for row in steps[k])))
        for name,cap in (("planned",None),("first",0),("once",1),("twice",2),("final",-1)):
            err={}
            residual=0
            for k in keys:
                s=steps[k]
                if cap is None:
                    estimate=float(runs[k]["predicted"])
                else:
                    p=s[min(cap,len(s)-1)]
                    estimate=float(p["end"])
                    residual+=int(p["drops"])!=0
                err[k]=abs(estimate-float(runs[k]["makespan"]))
            for c in ids:
                errors[c,name]=mean([err[c,m] for m in ROUNDS[:-1]])
            worst=max(err,key=err.get)
            longest=max(keys,key=lambda k:len(steps[k]))
            summary.append(dict(layer=layer,network=net,stage=name,n=len(keys),
                                wrong=sum(x!=0 for x in err.values()),mae=mean(list(err.values())),
                                p95=quantile(sorted(err.values()),.95),maximum=err[worst],
                                worst=worst[0],method=worst[1],residual=residual if cap is not None else "",
                                mean_passes=mean(counts),max_passes=max(counts),
                                longest=longest[0],long_round=longest[1]))
    return errors,summary,behavior


def clocks(times,phase):
    raw=defaultdict(list)
    for r in times:
        if phase=="both" or r["phase"]==phase:
            raw[r["case"],r["method"]].append(int(r["ns"]))
    return {key:median(v)/1000 for key,v in raw.items()}


def totals(groups,runs,logs):
    steps=defaultdict(int)
    for r in records(DATA,"bounds"):
        steps[r["case"],r["engine"]]+=int(r["sweeps"])
    index=defaultdict(list)
    for r in logs:
        index[r["case"],r["engine"]].append(r)
    for (layer,net),ids in groups.items():
        for m in METHODS:
            rec=[runs[c,m] for c in ids]
            metrics={"median_"+f:median(float(r[f]) for r in rec)
                     for f in ("makespan","compute","service","wait","utilization")}
            work={f:sum(int(r[f]) for r in rec) for f in ("trials","probes","excluded")}
            detail=[r for c in ids for r in index[c,m]]
            stops={f"stop_{k}":sum(r["stop"]==str(k) for r in detail) for k in range(1,5)}
            yield dict(layer=layer,network=net,method=m,n=len(ids),**metrics,**work,**stops,
                       disabled=sum(r["round"]=="full" and r["certified"]=="0" for r in detail),
                       stopped_cases=sum(any(int(r["stop"]) for r in index[c,m]) for c in ids),
                       skipped=sum(int(runs[c,"repair_all"]["trials"]) for c in ids)
                               -work["trials"]-work["excluded"] if detail else "",
                       sweeps=sum(steps[c,m] for c in ids) if steps[ids[0],m] else "")


def decisions(design,runs,m):
    for c,r in design.items():
        pick={k:runs[c,k]["pick"] for k in ("zero7","chain_stop","no_guard","first_raw","once_raw",
                                            "twice_raw","once_floor","twice_floor","floor_stop","repair_stop")}
        optimum=min(ROUNDS,key=lambda k:m[c,k])
        require(pick["repair_stop"]==optimum,"missed best round")
        loss={k+"_gap":m[c,k]-m[c,"repair_stop"] for k in pick if k!="repair_stop"}
        yield dict(case=c,layer=r["family"],network=r["network"],group=r["group"],**pick,**loss,
                   actual=m[c,"repair_stop"],planned=float(runs[c,"repair_stop"]["predicted"]))


def build():
    design,runs,logs,times=verify()
    groups=layers(design)
    m={k:float(v["makespan"]) for k,v in runs.items()}
    errors,summary,behavior=predictions(groups,runs)
    effects=[]
    costs=[]
    clocks_by_phase={q:clocks(times,q) for q in ("both","1","2")}
    for layer,ids in groups.items():
        for ref in ("planned","first","once","twice"):
            effects.append(contrast(design,ids,layer,"E",ref,"final",errors))
        pairs=[(a,"repair_stop") for a in METHODS if a!="repair_stop"]
        pairs+=[("chain_stop","no_guard"),("no_guard","first_raw"),("first_raw","once_raw"),
                ("once_raw","twice_raw"),("no_guard","once_floor"),("once_floor","twice_floor"),
                ("twice_floor","floor_stop"),("chain_stop","floor_stop")]
        for a,b in pairs:
            effects.append(contrast(design,ids,layer,"M",a,b,m))
        for phase,v in clocks_by_phase.items():
            for a,b in [(k,"repair_stop") for k in TIMED if k!="repair_stop"]+[
                    ("repair_all","repair_slot"),("chain_all","chain_stop"),("zero7","zero_stop")]:
                costs.append(contrast(design,ids,layer,"T",a,b,v,phase))
    require(sum(r["support"]!="" for r in effects+costs)==20,"formal comparisons")
    return {"behavior":behavior,"predictions":summary,"effects":effects,"timing":costs,
            "coverage":list(totals(groups,runs,logs)),"decisions":list(decisions(design,runs,m))}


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
