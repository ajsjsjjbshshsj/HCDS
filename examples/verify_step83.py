"""Reconstruct Step 8.3 decisions from archived Full trials and actual visits."""
import argparse
from collections import Counter, defaultdict
import csv
from itertools import groupby
from math import inf, isfinite, nextafter
from pathlib import Path

from step82 import check_historical
from summarize_step83 import METHODS, NEW, development, read, read_audit, require, summarize
from verify_step82 import check_artifacts, record_rows, trial_table


POSITIONS = ("case,method,prefix,task,processor,visit,winner,action,checks,incumbent_s,initial_s,"
             "certified,lower_s,eft_s,indegree,routes,hops,processed_hops,partial_ready_s,"
             "partial_bound_s,proof_link,latest_start_s,window_start_s,window_end_s,demand_s,available_s")
PROOF = POSITIONS.split(",")[-6:]
CUTS = ("pre", "lower", "capacity", "stop")


def check_decision(row, upper, trial, links, counts):
    """Only completed trials can set U. Full times are witnesses, never policy inputs."""
    method, action, checks = row["method"], row["action"], row["checks"]
    initial, lower = float(row["initial_s"]), float(row["lower_s"])
    ready, _, eft = trial
    require(row["certified"] in ("0", "1") and 0 <= initial <= lower <= eft == float(row["eft_s"]),
            "invalid bound or Full time")
    certified = row["certified"] == "1"
    routes, hops = int(row["routes"]), int(row["hops"])
    require(0 <= routes <= int(row["indegree"]) and hops >= 0, "invalid route counts")
    counts["unsafe"] += not certified
    counts["feasible"] += 1
    counts["queries"] += 0 if action == "pre" else routes
    counts["prepared_hops"] += hops if certified and action != "pre" else 0

    limit = nextafter(upper, inf) if upper is not None else inf
    before = method in ("pre", "both") and certified and initial > limit
    require((action == "pre") == before, "wrong before-route decision")
    if not certified:
        require(action in ("zero", "numeric") and not checks and lower == 0, "missing fallback")
    elif before:
        require(not checks and initial == lower, "unexpected post-route checks")
    elif upper is None:
        require(not checks and action == "evaluated", "check without incumbent")
    else:
        window = routes and lower <= upper and isfinite(limit)
        require(checks == ("LC" if window else "L") and (action == "lower") == (lower > limit),
                "incorrect lower or capacity check")
        if upper < lower <= limit or not isfinite(limit):
            require(action == "numeric", "missing numeric fallback")

    if action == "capacity":
        start, begin, end, demand, available = (float(row[k]) for k in PROOF[1:])
        require(checks == "LC" and 0 <= int(row["proof_link"]) < links and
                0 <= begin <= end <= start <= upper and 0 <= available < demand < inf,
                "invalid capacity witness")
    else:
        require(not any(row[k] for k in PROOF), "unexpected capacity witness")

    used = int(row["processed_hops"])
    partial, bound = float(row["partial_ready_s"]), float(row["partial_bound_s"])
    if action == "stop":
        require(method in ("stop", "both") and checks == "LC" and 0 < used < hops and
                0 <= partial <= ready and partial <= bound and limit < bound <= eft,
                "invalid partial trial")
        counts["partial_hops"] += used
        counts["trial_hops"] += used
    else:
        require(used == partial == bound == 0, "unexpected partial trial")
    if action in CUTS:
        require(upper is not None and eft > upper, "cut a winner or tie")
        counts[action] += 1
    else:
        require(action in ("evaluated", "numeric", "zero"), "unknown action")
        counts["evaluated"] += 1
        if action != "evaluated":
            counts[action] += 1
        counts["trial_hops"] += hops
        counts["ties"] += eft == upper


def check_task(rows, full, kept, case, counts):
    task = int(rows[0]["task"])
    p = int(case["processors"])
    require(len(rows) == p and {int(r["processor"]) for r in rows} == set(range(p)),
            "incomplete processor coverage")
    previous = best = None
    visit = 0
    for row in rows:
        proc, action = int(row["processor"]), row["action"]
        key = task, proc
        require(int(row["task"]) == task, "mixed tasks")
        if key not in full:
            require(action in ("memory", "unreachable") and key not in kept and
                    not row["visit"] and not row["incumbent_s"] and not row["eft_s"],
                    "incorrect rejection")
            counts[action] += 1
            continue
        rank = float(row["initial_s"]), proc
        require(int(row["visit"]) == visit and (previous is None or previous < rank),
                "wrong L0 visit order")
        previous = rank
        visit += 1
        upper = best[0] if best else None
        require((float(row["incumbent_s"]) if row["incumbent_s"] else None) == upper,
                "wrong incumbent")
        check_decision(row, upper, full[key], int(case["links"]), counts)
        if action in CUTS:
            require(key not in kept, "cut counted as a completed trial")
        else:
            require(kept.get(key) == full[key], "retained trial differs from Full")
            candidate = full[key][2], proc
            if best is None or candidate < best:
                best = candidate
    require(best and all(int(r["winner"]) == best[1] for r in rows), "wrong winner")
    return task


def compare_orders(rows, capacity, counts):
    """Hold the prefix and bounds fixed, reconstruct U in capacity's L order.

    Only use certified prefixes, where basis and capacity share all checks.
    The scheduled trials tell us which processors completed a trial in each
    order. No post-hoc information is sent back to the planner.
    """
    feasible = [r for r in rows if r["visit"] != ""]
    if any(r["certified"] != "1" for r in feasible):
        counts["uncertified_prefixes"] += 1
        return
    original = sorted(feasible, key=lambda r: (float(r["lower_s"]), int(r["processor"])))
    counts["compared_prefixes"] += 1
    counts["reordered"] += original != feasible
    counts["first_changed"] += original[0] != feasible[0]
    best = (inf, -1)
    for row in original:
        p = int(row["processor"])
        upper = best[0]
        other = float(row["incumbent_s"]) if row["incumbent_s"] != "" else inf
        old = (int(row["task"]), p) in capacity
        new = row["action"] not in CUTS
        eft = float(row["eft_s"])
        if old:
            require(float(row["lower_s"]) <= nextafter(upper, inf), "missing capacity lower cut")
            best = min(best, (eft, p))
        else:
            require(eft > upper, "capacity removed a winner or tie")
        require(upper != other or old == new, "different screening at identical U")
        counts["added"] += new and not old
        counts["saved"] += old and not new
        counts["added_hops"] += int(row["hops"]) if new and not old else 0
        counts["saved_hops"] += int(row["hops"]) if old and not new else 0
    require(best[1] == int(rows[0]["winner"]), "different winner in capacity order")


def verify_positions(directory, cases, audit, order_counts=None):
    trials = trial_table(directory, cases, audit, methods=METHODS)
    orders = {}
    for i in cases:
        full = trials[i, "full"]
        order = list(dict.fromkeys(t for t, p in full))
        require(len(order) == int(cases[i]["tasks"]), "missing Full tasks")
        orders[i] = order
        for m in METHODS[1:]:
            kept = trials[i, m]
            require(list(dict.fromkeys(t for t, p in kept)) == order and
                    all(full.get(k) == value for k, value in kept.items()), f"bad trial {i}/{m}")

    counts, prefixes = defaultdict(Counter), {}
    stream = read(directory, "positions", POSITIONS)
    for (i, m, prefix), block in groupby(stream, lambda r: (r["case"], r["method"], int(r["prefix"]))):
        require(i in cases and m in NEW and prefix == counts[i, m]["tasks"] < len(orders[i]),
                "unexpected case, method or prefix")
        try:
            rows = list(block)
            task = check_task(rows, trials[i, "full"], trials[i, m], cases[i], counts[i, m])
            require(task == orders[i][prefix], "task order differs from Full")
            if m == "basis" and order_counts is not None:
                group = "C" if cases[i]["family"] == "C" else "primary"
                compare_orders(rows, trials[i, "capacity"], order_counts[group])
            # Within this factorial ablation, neither switch changes the
            # visit order, the safety certificate or the incumbent trace.
            signature = [(r["processor"], r["initial_s"], r["certified"], r["incumbent_s"],
                          r["routes"], r["hops"]) for r in rows]
            require(prefixes.setdefault((i, prefix), signature) == signature,
                    "ablation changed prefix")
        except ValueError as e:
            raise ValueError(f"{i}/{m}/{prefix}: {e}") from e
        counts[i, m]["tasks"] += 1
    for i in cases:
        for m in NEW:
            ref = audit[i, m + ".light.cold"]
            # Rejected candidates lack a per-hop trace. Retain their measured
            # work instead of inferring zero cost for the failed route.
            fields = ("tasks", "memory", "unreachable", "feasible", "evaluated", "unsafe",
                      "numeric", "zero", "partial_hops", *CUTS)
            if not ref["unreachable"]:
                fields += ("queries", "prepared_hops", "trial_hops")
            for k in fields:
                require(counts[i, m][k] == ref[k], f"wrong reconstructed {k} for {i}/{m}")
    return sum(counts.values(), Counter())


def validate(directory, sources=False):
    check_artifacts(directory, sources)
    cases = development()
    audit = read_audit(directory, cases)
    check_historical(audit, step83=True)
    orders = defaultdict(Counter)
    totals = verify_positions(directory, cases, audit, orders)
    rebuilt = summarize(directory)
    summary = directory.parent / "summary" if directory.name == "data" else directory
    for key in ("groups", "work"):
        with (summary / f"{key}.csv").open(encoding="ascii", newline="") as f:
            require(list(csv.DictReader(f)) == record_rows(rebuilt[key]), f"summary changed: {key}")
    print(directory.name, "case comparisons", len(rebuilt["cases"]), "feasible", totals["feasible"],
          "retained ties", totals["ties"], "pre", totals["pre"], "stop", totals["stop"])
    for group, counts in orders.items():
        print(group, "capacity to basis", dict(counts))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--sources", action="store_true", help="also check original source digests")
    args = parser.parse_args()
    validate(args.directory, args.sources)


if __name__ == "__main__":
    main()
