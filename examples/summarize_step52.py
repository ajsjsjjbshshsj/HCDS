"""Check the Step 5.2 paired records and report host timings separately from trials."""
import argparse
import csv
import sys
from pathlib import Path
from statistics import median, quantiles

MODES = ("full", "ordered", "lower", "capacity", "slot")


def load(path, timing="timings"):
    def read(name, keys):
        rows = {}
        with (path / f"{name}.csv").open(encoding="utf-8", newline="") as stream:
            for row in csv.DictReader(stream):
                key = tuple(row[k] for k in keys)
                if key in rows:
                    raise ValueError(f"duplicate {name} {key}")
                rows[key] = row
        return rows

    cases = {key[0]: row for key, row in read("cases", ["case"]).items()}
    return cases, read("counts", ["case", "mode"]), read(timing, ["case", "mode"])


def validate(data):
    cases, counts, timings = data
    expected = {(i, m) for i in cases for m in MODES}
    if not cases or expected != counts.keys() or expected != timings.keys():
        raise ValueError("unpaired inputs or methods")
    for i in cases:
        final = counts[i, "slot"]
        feasible = int(counts[i, "full"]["trials"])
        for level, mode in enumerate(MODES):
            row, time = counts[i, mode], timings[i, mode]
            tried, zero, numeric = (int(row[k]) for k in ("trials", "zero", "numeric"))
            cuts = [int(row[k]) for k in MODES[2:]]
            if (min(tried, zero, numeric, *cuts) < 0 or zero + numeric > tried
                    or tried < int(cases[i]["tasks"]) or feasible != int(row["feasible"])
                    or tried + sum(cuts) != feasible):
                raise ValueError(f"trial accounting {i}/{mode}")
            if bool(row["min_loss_s"]) != any(cuts) or (any(cuts) and not float(row["min_loss_s"]) > 0):
                raise ValueError(f"missing or nonpositive strict margin {i}/{mode}")
            for j, k in enumerate(MODES[2:], 2):
                if int(row[k]) != (int(final[k]) if level >= j else 0):
                    raise ValueError(f"non-nested cuts {i}/{mode}")
            times = [int(time[f"t{k}_ns"]) for k in range(1, 6)]
            if min(times) < 0 or median(times) != int(time["median_ns"]):
                raise ValueError(f"invalid median {i}/{mode}")


def summarize(data, ids, mode, baseline="full"):
    _, counts, timings = data
    totals = {k: sum(int(counts[i, mode][k]) for i in ids)
              for k in ("feasible", "trials", "lower", "capacity", "slot", "zero", "numeric")}
    samples = [(i, int(timings[i, baseline]["median_ns"]), int(timings[i, mode]["median_ns"]))
               for i in ids]
    pairs = [(a / b, i) for i, a, b in samples if a and b]
    speeds = [s for s, _ in pairs]
    q1, mid, q3 = quantiles(speeds, n=4, method="inclusive") if len(pairs) >= 2 else (
        (speeds[0],) * 3 if speeds else (None,) * 3)
    worst, case = min(pairs, default=(None, None))
    return dict(**totals, valid=len(pairs), missing=len(samples) - len(pairs),
                faster=sum(s > 1 for s in speeds), equal=speeds.count(1),
                slower=sum(s < 1 for s in speeds),
                median_us=median(b for _, _, b in samples) / 1000,
                q1=q1, speedup=mid, q3=q3, worst=worst, worst_case=case)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, nargs="?", default=Path(__file__).with_name("step52"))
    parser.add_argument("--gcc", action="store_true", help="read timings_gcc.csv")
    parser.add_argument("--incremental", action="store_true", help="compare adjacent stages")
    args = parser.parse_args()
    data = load(args.path, "timings_gcc" if args.gcc else "timings")
    validate(data)
    cases = data[0]
    writer = csv.writer(sys.stdout, lineterminator="\n")
    for group in ("all", "legacy", "probe", "layered"):
        ids = [i for i, c in cases.items() if group == "all" or c["group"] == group]
        for j, mode in enumerate(MODES):
            baseline = MODES[j - 1] if args.incremental and j else "full"
            row = summarize(data, ids, mode, baseline)
            if group == "all" and mode == "full":
                writer.writerow(["group", "mode", "baseline", *row])
            writer.writerow([group, mode, baseline, *(round(v, 5) if isinstance(v, float) else v
                                                     for v in row.values())])


if __name__ == "__main__":
    main()
