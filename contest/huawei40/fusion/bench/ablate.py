"""Summarize incremental ablations from the same paired live cases."""
from pathlib import Path
import csv
from statistics import mean
from summarize import collect, write


def analyze():
    names = [f"level{i}" for i in range(6)]
    files = [Path(n+suffix) for n in names for suffix in (".csv", "-old.csv")]
    table = collect(files + [Path("fusion.csv"), Path("originals.csv")])
    order = list(table["level0"])
    assert len(order) == 38 and all(set(table[k]) == set(order) for k in names)
    out = []
    for i, key in enumerate(names+["fusion"]):
        prev = names[i-1] if i else "opt"
        current = [table[key][t] for t in order]
        pairs = [(a, table[prev][a["tag"]]) for a in current]
        ratios = [a["V"]/b["V"]-1 for a,b in pairs]
        out.append(dict(stage=key, previous=prev, n=len(order),
                        wins=sum(r<0 for r in ratios), ties=sum(r==0 for r in ratios),
                        losses=sum(r>0 for r in ratios), dV=mean(ratios),
                        mean_score=mean(a["score"] for a in current),
                        gain=mean(a["score"]-b["score"] for a,b in pairs),
                        mean_cpu=mean(a["cpu_s"] for a in current),
                        max_cpu=max(a["cpu_s"] for a in current),
                        worst=order[ratios.index(max(ratios))], worst_change=max(ratios)))
    write(Path("ablation.csv"),out)


if __name__ == "__main__":
    analyze()
