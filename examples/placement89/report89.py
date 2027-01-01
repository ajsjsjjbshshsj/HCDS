"""Rebuild paired effects and risk diagnostics. Uses only the verified offline archive."""
from collections import defaultdict
from math import exp, fsum, log
import argparse
import random
from statistics import median
from verify89 import HERE, METHODS, SCORES, TIMED, verify
from sources import csv_bytes

MAIN = ["full","wide","wide_x"]
PANEL = ["general","sync"]
OUT = HERE/"tables"


def layers(design):
    groups=defaultdict(list)
    for c,d in design.items():
        f=d["family"]
        groups[f].append(c)
        if f=="slot":
            groups["slot_"+d["tail"]].append(c)
        elif f=="public":
            groups["public_"+d["group"].rsplit("_",1)[0]].append(c)
            groups["public_"+("base" if d["target"]=="0" else "high")].append(c)
        else:
            groups[f+"_p"+d["processors"]].append(c)
            groups[f+"_"+d["network"]].append(c)
    return groups


def quantile(xs,p):
    x=p*(len(xs)-1)
    k=int(x)
    return xs[k]+(x-k)*(xs[min(k+1,len(xs)-1)]-xs[k])


def estimate(effects,confirm):
    means=[fsum(effects[k])/len(effects[k]) for k in sorted(effects)]
    n=len(means)
    point=exp(fsum(means)/n)
    if not confirm:
        return point,"","","",""
    # Keep variants in the same resampled cluster. Reuse matched draws per contrast.
    rng=random.Random(890701)
    sample=sorted(exp(fsum(rng.choices(means,k=n))/n) for _ in range(20000))
    return point,*(quantile(sample,p) for p in (.025,.975,.05/12,1-.05/12))


def effects(design,runs,groups):
    pairs=[(m,"both") for m in METHODS if m!="both"]
    pairs += [("full","wide"),("full","risk"),("full","joint"),("joint","wide"),
              ("joint","risk"),("x","risk"),("x","joint"),("wide_x","wide")]
    pairs += [("full",m) for m in METHODS if m not in ("full","both","joint","risk","wide")]
    rows=[]
    for layer,ids in groups.items():
        for a,b in pairs:
            by_group=defaultdict(list)
            diff={}
            ratio={}
            for c in ids:
                t,u=(float(runs[c,m]["makespan"]) for m in (a,b))
                ratio[c]=t/u
                diff[c]=u-t
                by_group[design[c]["group"]].append(log(t/u))
            confirm=layer in PANEL and a in MAIN and b=="both"
            r,lo,hi,adj_lo,adj_hi=estimate(by_group,confirm)
            worst=min(ids,key=lambda c:(ratio[c],c))
            most=min(ids,key=lambda c:(-diff[c],c))
            rows.append(dict(layer=layer,a=a,b=b,n=len(ids),groups=len(by_group),R=r,
                             low=lo,high=hi,adjusted_low=adj_lo,adjusted_high=adj_hi,
                             support=int(adj_lo>1) if confirm else "",
                             better=sum(v<0 for v in diff.values()),equal=sum(v==0 for v in diff.values()),
                             worse=sum(v>0 for v in diff.values()),median_delta_s=median(diff.values()),
                             worst=worst if diff[worst]>0 else "",max_slow_pct=max(0,100/ratio[worst]-100),
                             most_loss=most if diff[most]>0 else "",loss_s=max(0,diff[most])))
    return rows


def coverage(runs,groups):
    rows=[]
    for layer,ids in groups.items():
        for m in METHODS:
            obs=[runs[c,m] for c in ids]
            def total(field):
                return sum(int(r[field]) for r in obs)
            compared=total("compared")
            moves=total("moved")
            timings={"median_"+k:median(float(r[k]) for r in obs)
                     for k in ("makespan","compute","service","wait","utilization")}
            rows.append(dict(layer=layer,method=m,n=len(ids),**timings,trials=total("trials") or "",
                             eligible=sum(int(r["compared"])>0 for r in obs) if m in SCORES else "",
                             no_trigger=sum(not int(r["projections"]) for r in obs) if m in SCORES else "",
                             changed=sum(bool(r["first"]) for r in obs),
                             projections=total("projections"),rejected=total("rejected"),
                             compared=compared,extended=total("extended"),ties=total("ties"),
                             moved=moves,adopted=moves/compared if compared else ""))
    return rows


def interventions(prefix,groups):
    result=[]
    for layer,ids in groups.items():
        cases=set(ids)
        for origin in ("0","1"):
            subset=[r for r in prefix if r["case"] in cases and r["extended"]==origin]
            veto=[r for r in subset if (r["joint"],r["risk"])==("1","0")]
            new=[r for r in subset if (r["joint"],r["risk"])==("0","1")]
            # Positive means that risk made that one forced decision worse.
            diff=[float(r["keep_m"])-float(r["move_m"]) for r in veto]
            diff.extend(float(r["move_m"])-float(r["keep_m"]) for r in new)
            result.append(dict(layer=layer,extra=origin,n=len(ids),covered=len({r["case"] for r in subset}),
                               pairs=len(subset),joint=sum(int(r["joint"]) for r in subset),
                               risk=sum(int(r["risk"]) for r in subset),veto=len(veto),new=len(new),
                               better=sum(v<0 for v in diff),equal=sum(v==0 for v in diff),
                               worse=sum(v>0 for v in diff)))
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
    design,runs,prefix,times=verify()
    groups=layers(design)
    return {"effects":effects(design,runs,groups),"coverage":coverage(runs,groups),
            "prefix":interventions(prefix,groups),"cost":cost_rows(times,groups)}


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
