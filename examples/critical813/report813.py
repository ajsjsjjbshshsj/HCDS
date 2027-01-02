"""Confirmatory comparisons are limited to MAIN in general and sync."""
from collections import defaultdict, Counter
from math import exp, fsum, log
from statistics import median
import argparse
import random

from verify813 import HERE, TIMED, METHODS, ROUNDS, verify
from inputs811 import csv_bytes, require
from report89 import quantile

OUT=HERE/"tables"
from verify813 import DATA, records
from check813 import EXTRA
MAIN=[(m,"chain_stop") for m in "full guard6 fast zero7 suffix7 serial peft no_guard no_slot local".split()]
PAIRS=[(m,"chain_stop") for m in METHODS if m!="chain_stop"]
PAIRS+=[(m+"_bare","no_guard") for m in ("no_slot","no_link","local")]
PAIRS+=[(m,"no_guard") for m in ("zero7","suffix7","serial")]
CLOCKS=[(m,"chain_stop") for m in TIMED if m!="chain_stop"]
CLOCKS+=[("zero7","zero_stop"),("all7","suffix7"),("zero7","chain_all")]


def layers(design):
    out=defaultdict(list)
    for case,row in design.items():
        out[row["family"]].append(case)
    return out


def estimate(grouped,formal):
    means=[fsum(grouped[k])/len(grouped[k]) for k in sorted(grouped)]
    n=len(means)
    ratio=exp(fsum(means)/n)
    if not formal:
        return ratio,"","","",""
    rng=random.Random(813701)
    sample=sorted(exp(fsum(rng.choices(means,k=n))/n) for _ in range(20000))
    return ratio,*(quantile(sample,p) for p in (.025,.975,.05/40,1-.05/40))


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
        counts=Counter(runs[c,"chain_stop"]["pick"] for c in ids)
        for ref in ["guard6","fast","zero7","suffix7"]+EXTRA:
            switched=[c for c in ids if runs[c,"chain_stop"]["pick"]!=runs[c,ref]["pick"]]
            diff=[m[c,"chain_stop"]-m[c,ref] for c in switched]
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
                       prefix=sum(r["stop"]=="1" for r in logs),
                       tail=sum(r["stop"]=="2" for r in logs),
                       tail_cases=sum(any(r["stop"]=="2" for r in index[c,mode]) for c in ids),
                       omitted=sum(int(runs[c,"all7"]["trials"])-int(runs[c,mode]["trials"])
                                   -int(runs[c,mode]["excluded"]) for c in ids) if logs else "",
                       stopped=sum(r["stop"]!="0" for r in logs),
                       any_stop=sum(any(r["stop"]!="0" for r in index[c,mode]) for c in ids))


def suffix_effect(detail):
    # A tail cutoff often advances a cutoff that the prefix alone would reach
    # later. Match the same round before counting a newly eliminated suffix.
    base={(r["case"],r["round"]):r for r in detail if r["engine"]=="both7"}
    for r in detail:
        if r["engine"]!="suffix7":
            continue
        b=base[r["case"],r["round"]]
        require(b["incumbent"]==r["incumbent"],"cutoff incumbent drift")
        if r["stop"]!="2":
            require(all(b[k]==r[k] for k in ("tasks","stop","trials","probes","excluded")),
                    "changed prefix before deadline")
            continue
        require(int(r["tasks"])<int(b["tasks"]) and int(b["stop"]) in (0,1),"no earlier cutoff")
        yield dict(case=r["case"],round=r["round"],new_stop=int(b["stop"]=="0"),
                   incumbent=r["incumbent"],last=r["last"],finish=r["finish"],limit=r["limit"],
                   **{"saved_"+k:int(b[k])-int(r[k]) for k in ("tasks","trials","probes")})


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
    bank={(r["case"],r["round"]):r for r in detail if r["engine"]=="chain_all"}
    for layer,ids in groups.items():
        for c in ids:
            selected={a:runs[c,a]["pick"] for a in ["guard6","open6","fast","zero7","suffix7","chain_stop"]+EXTRA}
            choice=bank[c,selected["chain_stop"]]
            best=min(ROUNDS,key=lambda a:m[c,a])
            yield dict(layer=layer,case=c,group=design[c]["group"],**selected,
                       distinct=len({runs[c,k]["trace"] for k in ROUNDS}),
                       risk=float(choice["risk"]),planned=float(choice["planned"]),
                       zero_risk=float(bank[c,selected["zero7"]]["risk"]),
                       replay=m[c,"chain_stop"],vs_full=m[c,"chain_stop"]/m[c,"full"]-1,
                       vs_guard=m[c,"chain_stop"]/m[c,"guard6"]-1,
                       vs_fast=m[c,"chain_stop"]/m[c,"fast"]-1,
                       vs_zero=m[c,"chain_stop"]/m[c,"zero7"]-1,
                       hindsight=best,gap=m[c,"chain_stop"]-m[c,best])


def projection_summary(groups,runs,m):
    data={(r["case"],r["round"]):r for r in records(DATA,"features") if r["view"]=="complete"}
    for layer,ids in groups.items():
        for topology in ("all","rack","direct"):
            keys=[(c,k) for c in ids if topology=="all" or "_"+topology+"_" in c for k in ROUNDS[:-1]]
            error={k:abs(float(data[k]["projected"])-m[k]) for k in keys}
            stable=[k for k in keys if data[k]["inversions"]=="0"]
            quiet=[k for k in keys if data[k]["critical"]=="0"]
            yield dict(layer=layer,topology=topology,n=len(keys),stable=len(stable),
                       stable_wrong=sum(error[k]>0 for k in stable),quiet=len(quiet),
                       quiet_wrong=sum(error[k]>0 for k in quiet),exact=sum(not e for e in error.values()),
                       slot_binding=sum(int(data[k]["slot_edges"])>0 for k in keys),
                       planned_mae=fsum(abs(float(runs[k]["predicted"])-m[k]) for k in keys)/len(keys),
                       projected_mae=fsum(error.values())/len(keys),max_error=max(error.values()))


def strata(groups,m):
    for layer,ids in groups.items():
        for topology in ("rack","direct"):
            keep=[c for c in ids if "_"+topology+"_" in c]
            for ref in ["zero7","suffix7","no_guard","no_slot","local"]:
                loss={c:m[c,"chain_stop"]/m[c,ref]-1 for c in keep}
                yield dict(layer=layer,topology=topology,ref=ref,n=len(keep),
                           reduction=1-exp(fsum(log(x+1) for x in loss.values())/len(keep)),
                           wins=sum(x<0 for x in loss.values()),ties=sum(x==0 for x in loss.values()),
                           losses=sum(x>0 for x in loss.values()),max_loss=max(loss.values()))


def build():
    design,runs,detail,times=verify()
    groups=layers(design)
    m={k:float(v["makespan"]) for k,v in runs.items()}
    return {"topology":list(strata(groups,m)),
            "projection":list(projection_summary(groups,runs,m)),
            "effects":[contrast(design,ids,key,a,b,m) for key,ids in groups.items() for a,b in PAIRS],
            "coverage":list(coverage(groups,runs,detail)),"cost":list(cost_rows(design,times,groups)),
            "deadlines":list(suffix_effect(detail)),
            "phases":[dict(phase=i,**r) for i in ("1","2")
                      for r in cost_rows(design,[x for x in times if x["phase"]==i],groups)],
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
