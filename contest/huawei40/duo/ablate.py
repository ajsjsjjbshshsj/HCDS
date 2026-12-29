"""Compare exact integer costs from each stage of the same solver invocation."""
from argparse import ArgumentParser
import csv
from pathlib import Path
from statistics import mean


def summarize(path):
    with path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows or len({r["source_sha256"] for r in rows}) != 1:
        raise ValueError("Expected one measured solver variant per file")
    keys = ("prior", "relax", "trace", "V")
    for r in rows:
        values = [int(r[k]) for k in keys]
        if values != sorted(values, reverse=True) or values[-1] != sum(int(r[k]) for k in "DCF"):
            raise ValueError(f"Invalid progression in {r['tag']}")
    for a, b in [*zip(keys, keys[1:]), ("prior", "V")]:
        ratios = [int(r[b]) / int(r[a]) - 1 for r in rows]
        gains = [(int(r[a]) - int(r[b])) / int(r['base']) for r in rows if r["base"]]
        yield dict(mode=rows[0]["mode"], before=a, after=b, runs=len(rows),
                   improved=sum(x < 0 for x in ratios), unchanged=ratios.count(0),
                   mean_change=mean(ratios), mean_gain=mean(gains) if gains else "",
                   peak_cpu=max(float(r['cpu_s']) for r in rows))


def main():
    p = ArgumentParser(description=__doc__)
    p.add_argument("sources", nargs="+", type=Path)
    p.add_argument("--out", type=Path, required=True)
    args = p.parse_args()
    data = [s for source in args.sources for s in summarize(source)]
    with args.out.open("x", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(data[0]))
        w.writeheader()
        w.writerows(data)


if __name__ == "__main__":
    main()
