"""Recover one realised critical chain per selected fixed-plan replay."""
from collections import defaultdict
import argparse

from verify816 import DATA, CAT, records, read, blocks, require, HERE
from inputs811 import csv_bytes

from chains89 import chain

OUT=HERE/"tables"
MODES=("repair_stop","exact","once","adaptive")


def select(runs,design):
    selected={c for c in design if runs[c,"once"]["pick"]!=runs[c,"exact"]["pick"]}
    for r in read(OUT/"timing.csv"):
        if r["phase"]=="both" and r["target"] in ("adaptive","exact") and r["ref"] in ("exact","repair_stop","once","j1s1"):
            selected.update([r["worst"],r["absolute"]])
    return selected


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
