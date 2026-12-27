"""Per-tag medians, matched comparisons and timing variation from compare.py CSVs."""
import argparse
from collections import defaultdict
import csv
from pathlib import Path
from statistics import median, mean


def collect(sources):
    grouped = defaultdict(list)
    signature = {}
    labels = {}
    seen = set()
    for source in sources:
        with source.open(newline="") as f:
            for r in csv.DictReader(f):
                tag, mode = r["tag"], r["mode"]
                key = (tag, mode, int(r["trial"]))
                if key in seen:
                    raise ValueError(f"duplicate row {key}")
                seen.add(key)
                info = (r["suite"], r["group"], r["input_sha256"], r["base"], r["safe"])
                if signature.setdefault(tag, info) != info:
                    raise ValueError(f"mismatched inputs or reference costs for {tag}")
                if labels.setdefault(mode, r["source_sha256"]) != r["source_sha256"]:
                    raise ValueError(f"different sources labelled {mode}")
                for k in ("V", "D", "C", "F", "rss_kib", "last", "nodes"):
                    r[k] = int(r[k])
                for k in ("cpu_s", "score_safe", "util"):
                    r[k] = float(r[k])
                if r["V"] != r["D"] + r["C"] + r["F"]:
                    raise ValueError(f"V != D + C + F on {key}")
                grouped[tag, mode].append(r)
    table = defaultdict(dict)
    for (tag, mode), values in grouped.items():
        # Keep components from a single run matching median V where possible.
        values.sort(key=lambda r:(r["V"], int(r["trial"])))
        mid = len(values)//2
        a, b = values[(len(values)-1)//2], values[mid]
        m = {k: (a[k]+b[k])/2 for k in ("V", "D", "C", "F")}
        table[mode][tag] = dict(
            suite=a["suite"], group=a["group"], tag=tag, mode=mode,
            runs=len(values), nodes=a["nodes"], last=a["last"], **m,
            V_min=values[0]["V"], V_max=values[-1]["V"],
            rel_range=(values[-1]["V"] - values[0]["V"])/m["V"],
            cpu_s=median(r["cpu_s"] for r in values),
            cpu_max=max(r["cpu_s"] for r in values),
            rss_max=max(r["rss_kib"] for r in values),
            base=a["base"], safe=a["safe"],
            score=max(0., 2-m["V"]/int(a["base"])) if a["base"] else None,
            score_safe=max(0., 2-m["V"]/int(a["safe"])),
            util=median(r["util"] for r in values))
    return table


def segments(values):
    groups = defaultdict(list)
    for r in values:
        suite = r["suite"]
        groups["all"].append(r)
        groups[suite].append(r)
        groups[suite+"/"+r["group"]].append(r)
        groups[suite+("/online" if r["last"] else "/batch")].append(r)
        if r["runs"] > 1:
            groups["repeated"].append(r)
    return groups


def compare(groups, target, reference):
    for segment, cases in groups.items():
        if not cases:
            continue
        missing = [r["tag"] for r in cases if r["tag"] not in reference]
        if missing:
            raise ValueError(f"unpaired tags {missing}")
        pairs = [(r, reference[r["tag"]]) for r in cases]
        ratios = [a["V"]/b["V"]-1 for a,b in pairs]
        costs = [(a["score"],b["score"]) for a,b in pairs if a["score"] is not None]
        wins = sum(v<0 for v in ratios)
        ties = sum(v==0 for v in ratios)
        worst, best = ratios.index(max(ratios)), ratios.index(min(ratios))
        yield dict(
            segment=segment, candidate=target, reference=pairs[0][1]["mode"],
            cases=len(pairs), wins=wins, ties=ties, losses=len(pairs)-wins-ties,
            mean_change=mean(ratios), median_change=median(ratios),
            **{f"effect_{k}": mean((a[k]-b[k])/b["V"] for a,b in pairs) for k in ("D","C","F")},
            scored=len(costs), mean_score=mean(a for a,b in costs) if costs else None,
            mean_ref_score=mean(b for a,b in costs) if costs else None,
            mean_score_gain=mean(a-b for a,b in costs) if costs else None,
            safe_score_gain=mean(a["score_safe"]-b["score_safe"] for a,b in pairs),
            best_case=cases[best]["tag"], best_change=min(ratios),
            worst_case=cases[worst]["tag"], worst_change=max(ratios),
            mean_cpu_s=mean(a["cpu_s"] for a in cases),
            max_cpu_s=max(a["cpu_max"] for a in cases),
            peak_rss_kib=max(a["rss_max"] for a in cases),
            max_relative_range=max(a["rel_range"] for a in cases))


def write(path, data):
    if not data:
        raise ValueError("no comparisons to write")
    with open(path, "x", newline="") as f:
        out = csv.DictWriter(f, fieldnames=list(data[0]), lineterminator="\n")
        out.writeheader()
        out.writerows(data)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("sources", nargs="+", type=Path)
    cli.add_argument("--mode", required=True, help="one candidate label")
    cli.add_argument("--versus", default="opt,exp,v2", help="comma-separated reference labels")
    cli.add_argument("--prefix", required=True, help="create PREFIX-summary.csv and PREFIX-medians.csv")
    cli.add_argument("--suite", choices=["train","old","holdout","all"], default="all")
    args = cli.parse_args()
    table = collect(args.sources)
    included = {k:v for k,v in table[args.mode].items() if args.suite in (v["suite"],"all")}
    groups = segments(included.values())
    names = [m for m in args.versus.split(",") if m != args.mode]
    out = []
    for name in names:
        out.extend(compare(groups,args.mode,table[name]))
    write(args.prefix+"-summary.csv", out)
    write(args.prefix+"-medians.csv", [table[m][tag] for tag in included for m in (args.mode,*names)])
    for row in out:
        if "/" not in row["segment"]:
            print(row["segment"], row["reference"], row["wins"], row["ties"], row["losses"],
                  "dV", format(row["mean_change"], "+.3%"),
                  "dscore", format(row["mean_score_gain"], "+.6f") if row["scored"] else "n/a",
                  "worst", row["worst_case"], format(row["worst_change"], "+.3%"),
                  "peak_cpu", row["max_cpu_s"])


if __name__ == "__main__":
    main()
