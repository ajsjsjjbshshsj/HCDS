"""Reconstruct the pre-freeze margin sweep using only the used 8.10 inputs."""
import csv
import gzip
from collections import defaultdict
from statistics import geometric_mean

from inputs811 import HERE, read, csv_bytes, require


def read_gzip(file):
    with gzip.open(file,"rt",encoding="ascii",newline="") as stream:
        yield from csv.DictReader(stream)


def build():
    base=HERE.parent/"order810"
    runs={(r["case"],r["method"]):float(r["makespan"]) for r in read_gzip(base/"archive/runs.csv.gz")}
    groups=defaultdict(list)
    for row in read(base/"manifest.csv"):
        groups[row["family"]].append(row["case"])
    bank=defaultdict(list)
    for row in read_gzip(HERE/"development.csv.gz"):
        require(row["engine"]=="bank","wrong input set")
        if row["round"]!="wave":
            p,x,s=[float(row[k]) for k in ("planned","exposure","service")]
            bank[row["case"]].append((row["round"],p,x/(s+p)))
    require(len(bank)==400 and all(len(b)==6 for b in bank.values()),"development coverage")
    sweep=[]
    for f,ids in groups.items():
        for scale in (0,.1,.2,.3,.4,.5,.75,1.):
            def winner(c):
                return min(bank[c],key=lambda a:a[1]*(1+min(.20,scale*a[2])))[0]
            ratios=[runs[c,winner(c)]/runs[c,"full"] for c in ids]
            old=[runs[c,winner(c)]/runs[c,"guard6"] for c in ids]
            sweep.append(dict(family=f,n=len(ids),scale=scale,vs_full=round(1-geometric_mean(ratios),9),
                              vs_guard=round(1-geometric_mean(old),9),max_loss=round(max(ratios)-1,9),
                              losses=sum(x>1 for x in ratios),over10=sum(x>1.1 for x in ratios),
                              wins_guard=sum(x<1 for x in old),losses_guard=sum(x>1 for x in old)))
    return sweep


if __name__=="__main__":
    data=csv_bytes(build())
    require((HERE/"sweep.csv").read_bytes().replace(b"\r\n",b"\n")==data,"development sweep")
    print("verified 400 old inputs and 24 development summaries")
