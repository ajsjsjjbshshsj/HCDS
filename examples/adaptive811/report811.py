"""Confirmatory comparisons are limited to MAIN in general and sync."""
from collections import defaultdict, Counter
from math import exp, fsum, log
from statistics import median
import argparse
import random

from verify811 import HERE, TIMED, METHODS, ROUNDS, verify
from inputs811 import csv_bytes, require
from report89 import quantile

OUT=HERE/"tables"
MAIN=[(m,"fast") for m in "full guard6 serial peft dynamic5 fixed_s flat_s open_s dynamic6".split()]
PAIRS=[(m,"fast") for m in METHODS if m!="fast"]
PAIRS+=[("guard6","fixed5"),("fixed5","fixed_s"),("fixed5","dynamic5"),("guard6","dynamic6"),
        ("open6","open_s"),("full","guard6"),("full","open_s"),("full","fixed_s")]
CLOCKS=[(m,"fast") for m in TIMED if m!="fast"]+[("plain","cut"),("plain","cache")]


def layers(design):
    out=defaultdict(list)
    for case,row in design.items():
        f=row["family"]
        if f=="public":
            f=row["tail"]
            if f!="strict":
                f+="_native" if row["target"]=="0" else "_high"
        out[f].append(case)
    return out


def estimate(grouped,formal):
    means=[fsum(grouped[k])/len(grouped[k]) for k in sorted(grouped)]
    n=len(means)
    ratio=exp(fsum(means)/n)
    if not formal:
        return ratio,"","","",""
    rng=random.Random(811701)
    sample=sorted(exp(fsum(rng.choices(means,k=n))/n) for _ in range(20000))
    return ratio,*(quantile(sample,p) for p in (.025,.975,.05/36,1-.05/36))


def contrast(design,ids,layer,a,b,m):
    grouped=defaultdict(list)
    delta={}
    loss={}
    for c in sorted(ids):
        x,y=m[c,a],m[c,b]
        grouped[design[c]["group"]].append(log(x/y))
        delta[c]=y-x
        loss[c]=y/x-1
    formal=layer in ("general","sync") and (a,b) in MAIN
    r,lo,hi,adjlo,adjhi=estimate(grouped,formal)
    worst=max(loss,key=loss.get)
    dmax=max(delta,key=delta.get)
    return dict(layer=layer,a=a,b=b,groups=len(grouped),n=len(ids),ratio=r,reduction=1-1/r,
                lo=lo,hi=hi,adjlo=adjlo,adjhi=adjhi,support=int(adjlo>1) if formal else "",
                wins=sum(x<0 for x in delta.values()),ties=sum(x==0 for x in delta.values()),
                losses=sum(x>0 for x in delta.values()),over10=sum(m[c,b]>1.1*m[c,a] for c in ids),
                p95=quantile(sorted(loss.values()),.95),max_loss=loss[worst],worst=worst,
                max_seconds=delta[dmax],absolute=dmax,best=min(loss,key=loss.get))


def changes(groups,runs,m):
    for layer,ids in groups.items():
        counts=Counter(runs[c,"fast"]["pick"] for c in ids)
        for ref in ("guard6","dynamic5","dynamic6","fixed_s","open_s","flat_s"):
            switched=[c for c in ids if runs[c,"fast"]["pick"]!=runs[c,ref]["pick"]]
            diff=[m[c,"fast"]-m[c,ref] for c in switched]
            yield dict(layer=layer,ref=ref,n=len(ids),**{k:counts[k] for k in ROUNDS},
                       switched=len(diff),helped=sum(d<0 for d in diff),unchanged=diff.count(0),
                       hurt=sum(d>0 for d in diff))


def coverage(groups,runs,detail):
    index=defaultdict(list)
    for r in detail:
        index[r["case"],r["engine"]].append(r)
    for layer,ids in groups.items():
        for mode in METHODS:
            obs=[runs[c,mode] for c in ids]
            metrics={"median_"+k:median(float(r[k]) for r in obs)
                     for k in ("makespan","compute","service","wait","utilization")}
            work={k:sum(int(r[k]) for r in obs) for k in ("trials","probes","excluded")}
            logs=[r for c in ids for r in index[c,mode]]
            yield dict(layer=layer,method=mode,n=len(ids),**metrics,**work,
                       certified=sum(r["certified"]=="1" and r["round"]=="full" for r in logs),
                       stopped=sum(r["stopped"]=="1" for r in logs),
                       any_stop=sum(any(r["stopped"]=="1" for r in index[c,mode]) for c in ids))


def cost_rows(design,times,groups):
    raw=defaultdict(list)
    for r in times:
        raw[r["case"],r["method"]].append(int(r["ns"]))
    values={k:median(v) for k,v in raw.items()}
    for layer,ids in groups.items():
        for a,b in CLOCKS:
            ratios=defaultdict(list)
            for c in ids:
                ratios[design[c]["group"]].append(log(values[c,a]/values[c,b]))
            ratio=estimate(ratios,False)[0]
            worst=min(ids,key=lambda c:values[c,a]/values[c,b])
            yield dict(layer=layer,a=a,b=b,n=len(ids),ratio=ratio,reduction=1-1/ratio,
                       median_a_us=median(values[c,a] for c in ids)/1000,
                       median_b_us=median(values[c,b] for c in ids)/1000,
                       slower=sum(values[c,b]>values[c,a] for c in ids),
                       worst=worst,min_R=values[worst,a]/values[worst,b])


def decisions(design,groups,runs,m,detail):
    # Descriptive diagnostics only. The realised minimum never enters solve().
    bank={(r["case"],r["round"]):r for r in detail if r["engine"]=="bank"}
    for layer,ids in groups.items():
        for c in ids:
            selected={a:runs[c,a]["pick"] for a in ("guard6","fixed5","dynamic5","dynamic6",
                                                      "fixed_s","flat_s","open_s","fast")}
            choice=bank[c,selected["fast"]]
            pool=[a for a in ROUNDS if a!="wave"]
            best=min(pool,key=lambda a:m[c,a])
            yield dict(layer=layer,case=c,group=design[c]["group"],**selected,
                       margin=float(choice["margin"]),planned=float(choice["planned"]),
                       replay=m[c,"fast"],vs_full=m[c,"fast"]/m[c,"full"]-1,
                       vs_guard=m[c,"fast"]/m[c,"guard6"]-1,
                       vs_single=m[c,"fast"]/m[c,"serial"]-1,
                       hindsight=best,gap=m[c,"fast"]-m[c,best])


def build():
    design,runs,detail,times=verify()
    groups=layers(design)
    m={k:float(v["makespan"]) for k,v in runs.items()}
    return {"effects":[contrast(design,ids,key,a,b,m) for key,ids in groups.items() for a,b in PAIRS],
            "coverage":list(coverage(groups,runs,detail)),"cost":list(cost_rows(design,times,groups)),
            "decisions":list(decisions(design,groups,runs,m,detail)),
            "margin":list(changes(groups,runs,m))}


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--check",action="store_true")
    args=p.parse_args()
    tables=build()
    if not args.check:
        OUT.mkdir(exist_ok=True)
    for name,rows in tables.items():
        file=OUT/(name+".csv")
        formatted=[{k:(format(v,".10g") if isinstance(v,float) else v) for k,v in r.items()} for r in rows]
        data=csv_bytes(formatted)
        if args.check:
            if file.read_bytes().replace(b"\r\n",b"\n")!=data:
                raise ValueError("report changed "+name)
        else:
            file.write_bytes(data)
        print(name,len(rows),"rows")
