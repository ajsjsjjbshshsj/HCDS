"""Check archived evidence and reconstruct the screening opportunity counts."""
import argparse
from collections import Counter, defaultdict
import csv
import hashlib
from itertools import groupby
import json
from math import isfinite
from pathlib import Path

from step6 import ROOT, fingerprint, verify_files
from step82 import check_historical
from summarize_step82 import development, read, read_audit, require, summarize, METHODS

TRIALS = "case,method,task,processor,ready_s,start_s,eft_s"
POSITIONS = ("case,method,prefix,task,processor,visit,winner,action,checks,incumbent_s,lower_s,eft_s,"
             "indegree,routes,hops,shared_links,deadlines,old_upstream,proof_link,latest_start_s,"
             "window_start_s,window_end_s,demand_s,available_s")
FIELDS = ("positions", "memory", "unreachable", "feasible", "routes", "hops", "shared_links",
          "checked_lower", "checked_capacity", "checked_slot", "checked_tight",
          "lower", "capacity", "slot", "zero", "numeric", "evaluated", "kept_hops",
          "ties", "strict_kept", "strict_kept_hops", "window_opportunities")


def trial_table(directory, cases, audit, *, methods=METHODS):
    table = defaultdict(dict)
    for r in read(directory, "trials", TRIALS):
        i, m = r["case"], r["method"]
        t, p = int(r["task"]), int(r["processor"])
        require(i in cases and m in methods and 0 <= p < int(cases[i]["processors"])
                and 0 <= t < int(cases[i]["tasks"]), "foreign trial")
        timings = tuple(float(r[k]) for k in ("ready_s", "start_s", "eft_s"))
        require((t, p) not in table[i, m] and 0 <= timings[0] <= timings[1] <= timings[2]
                and isfinite(timings[2]),
                f"invalid trial {i} {m} {t} {p}")
        table[i, m][t, p] = timings
    for i in cases:
        for m in methods:
            require(len(table[i, m]) == audit[i, m + ".detail.cold"]["records"], "missing trials")
    return table


def check_task(rows, expected, retained, processors):
    """Use only completed trials to reconstruct U in actual visit order."""
    task = int(rows[0]["task"])
    require(len(rows) == processors and {int(r["processor"]) for r in rows} == set(range(processors)),
            "incomplete processor coverage")
    upper = best = previous = None
    seen = 0
    for r in rows:
        p, action = int(r["processor"]), r["action"]
        key = task, p
        require(int(r["task"]) == task, "mixed tasks")
        if key not in expected:
            require(action in ("memory", "unreachable") and key not in retained
                    and not r["visit"] and not r["eft_s"], "wrong rejection")
            continue
        rank = float(r["lower_s"]), p
        eft = expected[key][2]
        require(int(r["visit"]) == seen and (previous is None or previous < rank)
                and rank[0] <= eft == float(r["eft_s"]), "bad visit order or bound")
        previous = rank
        seen += 1
        u = float(r["incumbent_s"]) if r["incumbent_s"] else None
        require(u == upper, "wrong incumbent")
        if action in METHODS[2:]:
            require(key not in retained and upper is not None and eft > upper, "unsafe cut")
            if action == "lower":
                require(rank[0] > upper, "invalid lower cut")
            else:
                require(float(r["demand_s"]) > float(r["available_s"]), "invalid window")
        else:
            require(action in ("evaluated", "zero", "numeric") and
                    retained.get(key) == expected[key], "wrong retained trial")
            if best is None or (eft, p) < best:
                best = eft, p
                upper = eft
    require(best is not None and all(int(r["winner"]) == best[1] for r in rows), "wrong winner")
    return task


def count_position(totals, r):
    action = r["action"]
    totals["positions"] += 1
    if action in ("memory", "unreachable"):
        totals[action] += 1
        return
    totals["feasible"] += 1
    for field in ("routes", "hops", "shared_links"):
        totals[field] += int(r[field])
    for code, field in zip("LCST", ("lower", "capacity", "slot", "tight")):
        totals["checked_" + field] += code in r["checks"]
    if action != "evaluated":
        totals[action] += 1
    if action in METHODS[2:]:
        return
    totals["evaluated"] += 1
    totals["kept_hops"] += int(r["hops"])
    if r["incumbent_s"]:
        u, eft = float(r["incumbent_s"]), float(r["eft_s"])
        totals["ties"] += eft == u
        if eft > u:
            totals["strict_kept"] += 1
            totals["strict_kept_hops"] += int(r["hops"])
            # A contained subwindow needs at least two hops on a link to
            # distinguish it from the envelope, with unchanged input bounds.
            totals["window_opportunities"] += action == "evaluated" and int(r["shared_links"]) > 0


def profile(directory):
    cases = development()
    audit = read_audit(directory, cases)
    check_historical(audit)
    trials = trial_table(directory, cases, audit)
    grouped, seen = defaultdict(Counter), defaultdict(dict)
    stream = read(directory, "positions", POSITIONS)
    for (i, m, prefix), block in groupby(stream, lambda r: (r["case"], r["method"], int(r["prefix"]))):
        require(i in cases and m in METHODS[1:] and prefix == len(seen[i, m]), "bad prefix")
        rows = list(block)
        task = check_task(rows, trials[i, "full"], trials[i, m], int(cases[i]["processors"]))
        seen[i, m][prefix] = task
        family = cases[i]["family"]
        main = "C" if family == "C" else "primary"
        for r in rows:
            count_position(grouped[main, m, "all", "all"], r)
            if family != "C":
                count_position(grouped[family, m, "all", "all"], r)
            if r["visit"]:
                count_position(grouped[main, m, r["deadlines"], r["old_upstream"]], r)
    for i, case in cases.items():
        for m in METHODS[1:]:
            require(sorted(seen[i, m].values()) == list(range(int(case["tasks"])))
                    and seen[i, m] == seen[i, "ordered"], "missing tasks or changed order")
    return [dict(group=g, method=m, deadlines=d, old_upstream=u, **{k: v[k] for k in FIELDS})
            for (g, m, d, u), v in sorted(grouped.items())]

def record_rows(rows):
    # Compare numerically reconstructed rows as the canonical CSV representation.
    return [{k: "" if value is None else str(value) for k, value in r.items()} for r in rows]


def check_artifacts(directory, check_sources=False):
    meta = json.loads((directory / "run.json").read_text(encoding="utf-8"))
    require(set(meta["processes"]) == {"audit", "1", "2"}, "missing phase")
    require(meta["warmup_pairs"] == 1 and meta["rounds"] == 10, "unexpected timing protocol")
    if check_sources:
        verify_files(ROOT, meta["sources"])
    require(set(meta["data"]) == {"audit.csv", "clock1.csv", "clock2.csv", "positions.csv.gz",
                                 "trials.csv.gz", "timings1.csv.gz", "timings2.csv.gz"},
            "unexpected archive contents")
    for name, expected in meta["data"].items():
        path = directory / name
        digest = (fingerprint(path) if name.endswith(".csv")
                  else hashlib.sha256(path.read_bytes()).hexdigest())
        require(digest == expected, f"archive changed: {name}")


def validate(directory, sources=False):
    check_artifacts(directory, sources)
    rebuilt = summarize(directory)
    rebuilt["profile"] = profile(directory)
    for key in ("winner", "groups", "profile"):
        with (directory / f"{key}.csv").open(encoding="ascii", newline="") as f:
            require(list(csv.DictReader(f)) == record_rows(rebuilt[key]), f"summary changed: {key}")
    winners = [row["method"] for row in rebuilt["winner"] if row["selected"]]
    print(directory.name, "cases × contrasts", len(rebuilt["cases"]), "selected", winners)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--sources", action="store_true", help="also require the original benchmark sources")
    parser.add_argument("--write-profile", type=Path, help="rebuild the opportunity table to a new file")
    args = parser.parse_args()
    if args.write_profile:
        check_artifacts(args.directory, args.sources)
        rows = profile(args.directory)
        with args.write_profile.open("x", encoding="ascii", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
    else:
        validate(args.directory, args.sources)


if __name__ == "__main__":
    main()
