"""Check decisions and work counts on old 8.14 inputs only."""
from collections import Counter
import csv
import gzip

from study815 import HERE, PREV, require, read

LABELS="full ca_topo wave rank_q topo_q wave_q serial".split()


def check():
    with gzip.open(PREV/"archive/runs.csv.gz","rt",newline="") as src:
        winners={(r["case"],r["method"]):r["pick"] for r in csv.DictReader(src)}
    rows=read(HERE/"development.csv")
    require([(r["case"],int(r["variant"]),int(r["round"])) for r in rows]==
            [(r["case"],j,k) for r in read(PREV/"manifest.csv") for j in (0,2,4,7,8) for k in range(6)],
            "missing development input")
    for r in rows:
        target="once_raw" if r["variant"]=="8" else "repair_stop"
        require(LABELS[int(r["winner"])]==winners[r["case"],target],"choice changed")
        if int(r["stop"])==5:
            require(float(r["lower"])>float(r["incumbent"]),"weak certificate")
    for j in "02478":
        sample=[r for r in rows if r["variant"]==j]
        print(j,Counter(r["stop"] for r in sample),
              *[sum(int(r[k]) for r in sample) for k in ("tasks","probes","sweeps","checks")])


if __name__=="__main__":
    check()
