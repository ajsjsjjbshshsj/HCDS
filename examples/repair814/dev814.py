"""Prior data only. The model is evaluated after all schedules are frozen."""
import csv
import gzip
from study814 import PREV, HERE, read, require

LABELS="full ca_topo wave rank_q topo_q wave_q".split()


def check():
    with gzip.open(PREV/"archive/runs.csv.gz","rt",newline="") as stream:
        old={(r["case"],r["method"]):float(r["makespan"]) for r in csv.DictReader(stream)}
    rows=read(HERE/"development.csv")
    require([(r["case"],int(r["round"])) for r in rows]==
            [(r["case"],k) for r in read(PREV/"manifest.csv") for k in range(6)],"coverage")
    for net in ("direct","rack"):
        sample=[r for r in rows if "_"+net+"_" in r["case"]]
        def error(key):
            return sum(float(r[key])!=old[r["case"],LABELS[int(r["round"])]] for r in sample)
        errors=[error(k) for k in ("first","once","twice","final")]
        longest=max(sample,key=lambda r:int(r["passes"]))
        print(net,len(sample),errors,longest)
        require(errors[0]==(900 if net=="rack" else 0) and errors[-1]==0,"regression")
        require(all(1<=int(r["passes"])<=int(r["hops"])+1 for r in sample),"prefix")


if __name__=="__main__":
    check()
