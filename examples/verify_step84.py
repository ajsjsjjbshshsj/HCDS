"""Check archived Step 8.4 witnesses and reconstruct the incumbent at every visit."""
import argparse
from collections import Counter, defaultdict
import csv
from itertools import groupby
from math import inf, isfinite, nextafter
from pathlib import Path
from statistics import median

from step82 import check_historical
from summarize_step84 import (NEW, ORIGINAL, development, read, read_audit, require,
                              retained, summarize)
from verify_step82 import check_artifacts, record_rows


POSITIONS = ("case,method,prefix,task,processor,visit,winner,action,checks,incumbent_s,lower_s,eft_s,"
             "indegree,routes,hops,shared_links,deadlines,old_upstream,subwindow,proof_link,"
             "latest_start_s,window_start_s,window_end_s,demand_s,available_s,members")
PROOF = POSITIONS.split(",")[-7:]
PREFIX = ("task", "processor", "visit", "winner", "incumbent_s", "lower_s", "eft_s",
          "indegree", "routes", "hops", "shared_links", "deadlines", "old_upstream")
CUTS = ("lower", "capacity")


def check_window(r, upper, links, routes, hops, shared):
    require(r["checks"] == "LC" and upper is not None and 0 <= int(r["proof_link"]) < links,
            "window without a checked link")
    start, begin, end, demand, free = (float(r[k]) for k in PROOF[1:-1])
    require(0 <= begin < end <= start <= upper and 0 <= free < demand < inf, "invalid window")
    # The C++ audit reconstructs the route and full set of contained hops.
    # The archive additionally binds every witness to candidate-local input IDs.
    members = set()
    for item in r["members"].split("|"):
        i, j = map(int, item.split(":"))
        require(0 <= i < routes and 0 <= j < hops and i not in members, "invalid or repeated member")
        members.add(i)
    if r["subwindow"] == "1":
        require(r["method"] in ("suffix", "limited", "fast", "propfast") and shared,
                "subwindow disabled or not shared")


def check_position(r, upper, links, totals):
    action = r["action"]
    bound, eft = float(r["lower_s"]), float(r["eft_s"])
    routes, hops, shared = (int(r[k]) for k in ("routes", "hops", "shared_links"))
    require(0 <= routes <= int(r["indegree"]) and 0 <= shared * 2 <= hops and
            (not hops or routes) and (not shared or routes >= 2) and
            r["deadlines"] in (("single", "multiple") if shared else ("none",)) and
            r["old_upstream"] in ("0", "1"), "invalid link profile")
    require(r["subwindow"] in ("0", "1"), "invalid subwindow flag")
    if action == "capacity":
        check_window(r, upper, links, routes, hops, shared)
    else:
        require(r["subwindow"] == "0" and not any(r[k] for k in PROOF), "unexpected proof")

    if action in ("numeric", "zero") and not r["checks"]:
        require(bound == 0, "fallback with nonzero bound")
    elif upper is None:
        require(action == "evaluated" and not r["checks"], "screening before incumbent")
    else:
        limit = nextafter(upper, inf)
        window = routes and bound <= upper and isfinite(limit)
        require(r["checks"] == ("LC" if window else "L") and
                (action == "lower") == (bound > limit), "wrong screening level")
        if not window and action != "lower":
            require(action == ("numeric" if bound > upper or not isfinite(limit) else "evaluated"),
                    "missing adjacent-float fallback")
        require(action != "zero", "late zero fallback")
    totals["feasible"] += 1
    totals["routes"] += routes
    totals["subwindow"] += int(r["subwindow"])
    if action != "evaluated":
        totals[action] += 1
    if action not in CUTS:
        totals["evaluated"] += 1
        totals["ties"] += upper == eft
        totals["trial_hops"] += hops


def check_task(rows, full, kept, case, totals):
    task = int(rows[0]["task"])
    p = int(case["processors"])
    require(len(rows) == p and {int(r["processor"]) for r in rows} == set(range(p)),
            "incomplete processor coverage")
    seen = 0
    previous = best = None
    for r in rows:
        proc, action = int(r["processor"]), r["action"]
        key = task, proc
        require(int(r["task"]) == task, "mixed tasks")
        if key not in full:
            require(action in ("memory", "unreachable") and key not in kept and
                    not any(r[k] for k in ("visit", "incumbent_s", "lower_s", "eft_s",
                                         "routes", "hops", *PROOF)), "invalid rejection")
            totals[action] += 1
            continue
        rank = float(r["lower_s"]), proc
        eft = full[key][2]
        require(int(r["visit"]) == seen and (previous is None or previous < rank)
                and 0 <= rank[0] <= eft == float(r["eft_s"]), "wrong visit, bound or EFT")
        previous = rank
        seen += 1
        upper = best[0] if best else None
        require((float(r["incumbent_s"]) if r["incumbent_s"] else None) == upper, "wrong incumbent")
        check_position(r, upper, int(case["links"]), totals)
        if action in CUTS:
            require(key not in kept and upper is not None and eft > upper, "cut a winner or tie")
        else:
            require(action in ("evaluated", "zero", "numeric") and kept.get(key) == full[key],
                    "wrong retained trial")
            if best is None or (eft, proc) < best:
                best = eft, proc
    require(best and all(int(r["winner"]) == best[1] for r in rows), "wrong winner")
    return task


def check_original(rows, i, trials):
    """The original pruning levels have the same visit key, but Full uses processor ID."""
    full = trials[i, "full"]
    for r in rows:
        if not r["visit"]:
            continue
        key = int(r["task"]), int(r["processor"])
        u = float(r["incumbent_s"]) if r["incumbent_s"] else None
        require((key not in trials[i, "lower"]) == (r["action"] == "lower"),
                "first-stage decision changed")
        for m in ORIGINAL[1:]:
            if key not in trials[i, m]:
                require(u is not None and full[key][2] > u, "unsafe original cut")
        if r["old_upstream"] == "0":
            for left, right in (("tight", "prop"), ("fast", "propfast")):
                require((key in trials[i, left]) == (key in trials[i, right]),
                        "propagation changed a cut without upstream reservations")


def interactions(cases, trials):
    """How often are both propagation and subwindows necessary on the same position?"""
    totals = defaultdict(Counter)
    for i, case in cases.items():
        # The denominator requires survival under either mechanism in isolation.
        kept = trials[i, "tight"].keys() & trials[i, "fast"].keys() & trials[i, "prop"].keys()
        both = len(kept - trials[i, "propfast"].keys())
        group = case["family"]
        for g in ([group] if group == "C" else [group, "primary"]):
            totals[g].update(eligible=len(kept), added=both, cases=int(both > 0))
    return {g: dict(counts) for g, counts in totals.items()}


def collect_witnesses(rows, i, trials, witnesses):
    """Keep the exact incremental cuts and expose the matched ablations."""
    for r in rows:
        if r["method"] not in ("fast", "propfast") or r["subwindow"] != "1":
            continue
        key = int(r["task"]), int(r["processor"])
        kept = {f"kept_{m}": int(key in trials[i, m]) for m in
                ("capacity", "slot", "tight", "suffix", "limited", "fast", "prop", "propfast")}
        require(kept["kept_tight" if r["method"] == "fast" else "kept_prop"],
                "incremental witness did not pass its envelope")
        subset = {k: r[k] for k in ("case", "method", "prefix", "task", "processor", "visit",
                                    "winner", "incumbent_s", "lower_s", "eft_s", *PROOF)}
        witnesses.append(dict(**subset, **kept))


def verify_positions(directory, cases, audit, trials=None, witnesses=None):
    if trials is None:
        trials = retained(directory, cases, audit)
    orders = {i: list(dict.fromkeys(t for t, p in trials[i, "full"])) for i in cases}
    visits, totals = {}, defaultdict(Counter)
    stream = read(directory, "positions", POSITIONS)
    for (i, m, prefix), block in groupby(stream, lambda r: (r["case"], r["method"], int(r["prefix"]))):
        require(i in cases and m in NEW and prefix == totals[i, m]["tasks"] < len(orders[i]),
                "invalid case, method or prefix")
        try:
            rows = list(block)
            t = check_task(rows, trials[i, "full"], trials[i, m], cases[i], totals[i, m])
            require(t == orders[i][prefix], "task order differs from Full")
            if witnesses is not None:
                collect_witnesses(rows, i, trials, witnesses)
            # Compare U at each visit, not just the winner after all positions.
            signature = [tuple(r[k] for k in PREFIX) for r in rows]
            if (i, prefix) not in visits:
                check_original(rows, i, trials)
                visits[i, prefix] = signature
            require(visits[i, prefix] == signature, "visit order, bound or prefix changed")
        except ValueError as e:
            raise ValueError(f"{i}/{m}/{prefix}: {e}") from e
        totals[i, m]["tasks"] += 1
    for i in cases:
        for m in NEW:
            ref = audit[i, m + ".light.cold"]
            v = totals[i, m]
            for k in ("tasks", "feasible", "lower", "capacity", "subwindow", "evaluated", "zero", "numeric"):
                require(v[k] == ref[k], f"wrong reconstructed {k} for {i}/{m}")
            if not v["unreachable"]:
                require(v["routes"] == ref["searches"] and v["trial_hops"] == ref["trial_hops"],
                        f"wrong reconstructed work for {i}/{m}")
    return sum(totals.values(), Counter())


def marginal_cost(cases, trials, timings):
    """Post-hoc work and time breakdown. Never used to select a scheduler."""
    pairs = (("capacity", "fast"), ("slot", "fast"), ("tight", "fast"),
             ("tight", "suffix"), ("limited", "fast"), ("prop", "propfast"))
    buckets = defaultdict(list)
    for row in timings:
        a, out, route = row["a"].split(".")
        b, other_out, other_route = row["b"].split(".")
        i = row["case"]
        if (a, b) not in pairs or out != "light" or cases[i]["family"] == "C":
            continue
        require((out, route) == (other_out, other_route), "mixed modes")
        left, right = trials[i, a].keys(), trials[i, b].keys()
        added, lost = len(left - right), len(right - left)
        for g in ("primary", "added" if added else "no_added"):
            buckets[a, b, route, g].append((row, added, lost))

    result = []
    for (a, b, route, g), items in sorted(buckets.items()):
        valid = [(r, new, lost) for r, new, lost in items if r["status"] == "ok"]
        added = sum(new for _, new, _ in valid)
        lost = sum(back for _, _, back in valid)
        # Each input contributes one median time difference. This is a net
        # scheduling cost across the group, not time spent inside a check.
        extra = -sum(r["delta_ns"] for r, _, _ in valid)
        result.append(dict(a=a, b=b, routing=route, group=g, n=len(valid),
                           missing=len(items) - len(valid), added=added, lost=lost,
                           faster=sum(r["ratio"] > 1 for r, _, _ in valid),
                           median_ratio=median(r["ratio"] for r, _, _ in valid) if valid else None,
                           net_extra_ns=extra,
                           ns_per_added=(extra / added if added and not lost else None)))
    return result


def check_table(path, rows, create):
    if create:
        with path.open("x", newline="", encoding="ascii") as f:
            writer = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
    else:
        with path.open(encoding="ascii", newline="") as f:
            require(list(csv.DictReader(f)) == record_rows(rows), f"changed {path.name}")


def validate(directory, sources=False, output=None):
    check_artifacts(directory, sources)
    cases = development()
    audit = read_audit(directory, cases)
    check_historical(audit, step83=True)
    trials = retained(directory, cases, audit)
    witnesses = []
    totals = verify_positions(directory, cases, audit, trials, witnesses)
    rebuilt = summarize(directory, cases=cases, audit=audit, trials=trials)
    summary = directory.parent / "summary" if directory.name == "data" else directory
    for key in ("groups", "work", "gains"):
        with (summary / f"{key}.csv").open(encoding="ascii", newline="") as f:
            require(list(csv.DictReader(f)) == record_rows(rebuilt[key]), f"summary changed: {key}")
    costs = marginal_cost(cases, trials, rebuilt["cases"])
    if output is not None or directory.name != "data":
        target = output or summary
        check_table(target / "marginal.csv", costs, output is not None)
        check_table(target / "witnesses.csv", witnesses, output is not None)
    print(directory.name, "case comparisons", len(rebuilt["cases"]), "feasible", totals["feasible"],
          "retained ties", totals["ties"], "subwindow", totals["subwindow"])
    print("propfast only", interactions(cases, trials))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--sources", action="store_true", help="also check original source digests")
    parser.add_argument("--export", type=Path, help="existing directory for new marginal and witness tables")
    args = parser.parse_args()
    validate(args.directory, args.sources, args.export)


if __name__ == "__main__":
    main()
