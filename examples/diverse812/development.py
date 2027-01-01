"""Choose a risk scale only on previously used graphs, never on new outcomes."""
import csv
import gzip
import sys
from collections import defaultdict
from pathlib import Path
from statistics import geometric_mean

HERE=Path(__file__).resolve().parent
PREV=HERE.parent/"adaptive811"
sys.path.insert(0,str(PREV))
from inputs811 import csv_bytes,read,require

ROUNDS="full ca_topo wave rank_q topo_q wave_q serial".split()


def sweep():
    with gzip.open(PREV/"archive/runs.csv.gz","rt",encoding="ascii",newline="") as src:
        runs={(r["case"],r["method"]):r for r in csv.DictReader(src)}
    bank=defaultdict(dict)
    for r in read(HERE/"development.csv"):
        c=r["case"]
        k=ROUNDS[int(r["round"])]
        require(r["planned"]==runs[c,k]["predicted"],"development plan")
        bank[c][k]=float(r["planned"]),float(r["disorder"])
    groups=defaultdict(list)
    for row in read(PREV/"manifest.csv"):
        groups[row["family"]].append(row["case"])
    require(len(bank)==404 and all(list(b)==ROUNDS for b in bank.values()),"incomplete development")
    def m(c,k):
        return float(runs[c,k]["makespan"])
    def choice(c,scale,protect):
        def score(k):
            p,d=bank[c][k]
            return p if protect and k=="full" else p+scale*d
        return min(ROUNDS,key=score)
    for protect in (False,True):
        for scale in (0,.05,.1,.2,.3,.5,.75,1):
            for name,ids in groups.items():
                values=[m(c,choice(c,scale,protect)) for c in ids]
                row=dict(protect=int(protect),scale=scale,layer=name,n=len(ids))
                for ref in ("full","guard6","fast","open"):
                    ratios=[x/m(c,choice(c,0,False) if ref=="open" else ref) for c,x in zip(ids,values)]
                    row[ref]=round(1-geometric_mean(ratios),8)
                    row["worst_"+ref]=round(max(ratios)-1,8)
                    row["tail_"+ref]=sum(t>1.1 for t in ratios)
                yield row


if __name__=="__main__":
    out=HERE/"sweep.csv"
    data=csv_bytes(list(sweep()))
    if "--init" in sys.argv:
        with out.open("xb") as dest:
            dest.write(data)
    require(data==out.read_bytes().replace(b"\r\n",b"\n"),"development drift")
    print("verified 404 previously used inputs, 48 rows")
