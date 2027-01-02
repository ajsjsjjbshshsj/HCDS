"""Rebuild a development-only sweep from the previously used 8.12 archives."""
import csv
import gzip
from collections import defaultdict
from pathlib import Path
from statistics import geometric_mean
import sys

HERE=Path(__file__).resolve().parent
PREV=HERE.parent/"diverse812"
sys.path.insert(0,str(HERE.parent/"adaptive811"))
from inputs811 import csv_bytes,read,require

ROUNDS="full ca_topo wave rank_q topo_q wave_q serial".split()


def sweep():
    with gzip.open(PREV/"archive/runs.csv.gz","rt",encoding="ascii",newline="") as src:
        runs={(r["case"],r["method"]):r for r in csv.DictReader(src)}
    groups=defaultdict(list)
    plans=defaultdict(dict)
    for row in read(PREV/"manifest.csv"):
        groups[row["family"]].append(row["case"])
    for r in read(HERE/"development.csv"):
        c,k=r["case"],ROUNDS[int(r["round"])]
        p,q=float(r["planned"]),float(r["projected"])
        require(p==float(runs[c,k]["predicted"]),"different library")
        plans[c][k]=(p,max(0.,q-p),int(r["critical"]),int(r["inversions"]))
    require(len(plans)==384 and all(list(b)==ROUNDS for b in plans.values()),"development coverage")
    def m(c,k):
        return float(runs[c,k]["makespan"])
    for scale in (0.,.25,.5,.75,1.,1.25):
        for margin in (0.,.025,.05,.10,.15):
            for layer,ids in groups.items():
                row=dict(scale=scale,margin=margin,layer=layer,n=len(ids))
                vals=[]
                changes=0
                for c in ids:
                    bank=plans[c]
                    def score(k):
                        p,d,_,_=bank[k]
                        return p+scale*d
                    k=min(bank,key=score)
                    if margin and bank[k][2] and bank["serial"][0]<score(k)*(1+margin):
                        changes+=1
                        k="serial"
                    vals.append(m(c,k))
                row["guarded"]=changes
                for ref in ("full","guard6","fast","zero7","suffix7","serial"):
                    ratios=[v/m(c,ref) for c,v in zip(ids,vals)]
                    row[ref]=round(1-geometric_mean(ratios),9)
                    row["worst_"+ref]=round(max(ratios)-1,9)
                    row["tail_"+ref]=sum(x>1.1 for x in ratios)
                yield row


if __name__=="__main__":
    file=HERE/"sweep.csv"
    data=csv_bytes(list(sweep()))
    if "--init" in sys.argv:
        with file.open("xb") as dest:
            dest.write(data)
    require(data==file.read_bytes().replace(b"\r\n",b"\n"),"development drift")
    print("verified 384 prior cases, 90 development rows")
