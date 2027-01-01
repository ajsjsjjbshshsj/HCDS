"""All contrasts are determined before inspecting held-out makespans."""
from collections import defaultdict, Counter
from math import exp, fsum, log
from statistics import median
import argparse
import random

from verify810 import HERE, TIMED, METHODS, GRID, verify
from inputs810 import csv_bytes, require
from report89 import quantile

OUT=HERE/"tables"
MAIN=[(m,"guard6") for m in ("full","both","ca_topo","peft","net6")]
MAIN+=[("full","wave"),("rank_q","wave_q"),("wave","wave_q"),("wave_net","wave_q")]
EXTRA=[(m,"guard6") for m in METHODS if m!="guard6"]+[("full",m) for m in METHODS if m!="full"]
EXTRA+=[("full","rank_q"),("ca_topo","topo_q"),("rank_net","rank_q"),("topo_net","topo_q"),
        ("ca_topo","wave"),("topo_q","wave_q"),("rank_net","wave_net"),("rank_q","topo_q"),
        ("serial","rank_q"),("serial","peft"),("full","open6")]
PAIRS=list(dict.fromkeys(MAIN+EXTRA))


def layers(design):
    out=defaultdict(list)
    for case,row in design.items():
        f=row["family"]
        out[f].append(case)
        if f=="public":
            out[f+"_"+row["group"].split("_")[0]].append(case)
            out[f+("_native" if row["target"]=="0" else "_high")].append(case)
        else:
            for tag in [row["network"],"p"+row["processors"],"ccr"+row["target"]]:
                out[f+"_"+tag].append(case)
    return out


def estimate(grouped,formal):
    means=[fsum(grouped[k])/len(grouped[k]) for k in sorted(grouped)]
    n=len(means)
    ratio=exp(fsum(means)/n)
    if not formal:
        return ratio,"","","",""
    rng=random.Random(810701)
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


def guard_rows(groups,runs,m):
    result=[]
    for layer,ids in groups.items():
        blocked=[c for c in ids if runs[c,"guard6"]["pick"]!=runs[c,"open6"]["pick"]]
        def cmp(c):
            return m[c,"guard6"]-m[c,"open6"]
        for c in blocked:
            require(runs[c,"guard6"]["pick"]=="full","wrong fallback")
        picks=Counter(runs[c,"guard6"]["pick"] for c in ids)
        metrics=dict(layer=layer,n=len(ids),**{k:picks[k] for k in GRID[:3]+GRID[6:]},
                     blocked=len(blocked),saved=sum(cmp(c)<0 for c in blocked),
                     flat=sum(cmp(c)==0 for c in blocked),missed=sum(cmp(c)>0 for c in blocked))
        result.append(metrics)
    return result


def coverage(groups,runs,detail):
    index={(r["case"],r["method"]):r for r in detail}
    result=[]
    for layer,ids in groups.items():
        for mode in METHODS:
            obs=[runs[c,mode] for c in ids]
            clocks={"median_"+k:median(float(r[k]) for r in obs)
                    for k in ("makespan","compute","service","wait","utilization")}
            work={k:sum(int(r[k]) for r in obs) for k in ("trials","probes","delayed")}
            info=[index[c,r["pick"] if r["pick"]!="na" else mode]
                  for c,r in zip(ids,obs) if mode in GRID or r["pick"]!="na"]
            changes=[i["moved"] for i in info]
            result.append(dict(layer=layer,method=mode,n=len(ids),**clocks,**work,
                               changed=sum(v>0 for v in changes) if info else "",
                               moves=sum(changes) if info else "",
                               tasks=sum(i["tasks"] for i in info) if info else "",
                               single=sum(i["single_processor"] for i in info) if info else ""))
    return result


def cost_rows(times,groups):
    raw=defaultdict(list)
    for r in times:
        raw[r["case"],r["a"],r["b"]].append(r)
    rows=[]
    for layer,ids in groups.items():
        for a,b in TIMED:
            ratios={}
            changes=[]
            flips=[0,0]
            left,right=[],[]
            for c in ids:
                data=raw[c,a,b]
                def value(k,s=None):
                    return median(int(r[k+"_ns"]) for r in data if not s or r[s[0]]==s[1])
                x,y=value("a"),value("b")
                left.append(x)
                right.append(y)
                ratios[c]=x/y
                changes.append(y-x)
                for j,(field,u,v) in enumerate((("order","AB","BA"),("phase","1","2"))):
                    delta=[value("b",(field,t))-value("a",(field,t)) for t in (u,v)]
                    flips[j]+=delta[0]*delta[1]<0
            worst=min(ids,key=lambda c:(ratios[c],c))
            rows.append(dict(layer=layer,a=a,b=b,n=len(ids),median_a_us=median(left)/1000,
                             median_b_us=median(right)/1000,median_R=median(ratios.values()),
                             median_delta_us=median(changes)/1000,slower=sum(v>0 for v in changes),
                             order_flips=flips[0],process_flips=flips[1],min_R=ratios[worst],worst=worst))
    return rows


def build():
    design,runs,detail,times=verify()
    groups=layers(design)
    m={k:float(v["makespan"]) for k,v in runs.items()}
    return {"effects":[contrast(design,ids,key,a,b,m) for key,ids in groups.items() for a,b in PAIRS],
            "coverage":coverage(groups,runs,detail),"cost":cost_rows(times,groups),
            "margin":guard_rows(groups,runs,m)}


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
