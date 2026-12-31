"""Rebuild the controlled development experiment from independent Step 8.6 records."""
import argparse
from collections import Counter, defaultdict
import csv
from itertools import groupby
from math import isfinite, nextafter, inf
from pathlib import Path
from statistics import median

from step6 import ROOT
from summarize_step82 import per_case, per_group, read, read_process, require


METHODS = ("full", "lower", "capacity", "tight", "packed", "fast", "single", "multi", "relax")
CONTRASTS = (
    ("full", "capacity"), ("full", "fast"), ("full", "multi"), ("lower", "capacity"),
    ("capacity", "fast"), ("capacity", "multi"), ("tight", "packed"), ("packed", "fast"),
    ("tight", "fast"), ("single", "multi"), ("single", "relax"), ("fast", "multi"),
    ("full", "relax"), ("full", "packed"),
)
SEED = 8606100
INPUTS = ("case,group,family,topology,arrival,speed,layout,seed,tasks,edges,processors,degree,"
          "max_indegree,target,actual,latency,work_mi,bytes,shared_edges,queued_hops,wait_s,makespan_s,primary")
REJECTED = "case,reason,target,actual"
AUDIT = ("case,method,feasible,evaluated,records,lower,capacity,zero,numeric,subwindow,"
         "envelopes,windows,queries,peak_bytes,shared,multiple,searches,hits,trial_hops,"
         "feature_ns,decision_ns,check_ns,makespan_s,status")
COUNTS = AUDIT.split(",")[2:-2]
POSITIONS = ("case,prefix,task,processor,visit,winner,incumbent_s,lower_s,eft_s,lower,"
             "capacity,tight,fast,multi,relax,bin,shared,indegree,tight_numeric")


def label(method):
    return method + ".light.cache"


PAIRS = [(label(a), label(b)) for a, b in CONTRASTS]


def read_inputs(directory):
    cases = {}
    for r in read(directory, "inputs", INPUTS):
        i = r["case"]
        n, p, edges = int(r["tasks"]), int(r["processors"]), int(r["edges"])
        require(i and i not in cases and r["group"] and r["family"] in ("join", "chain", "public", "small")
                and r["primary"] in ("0", "1") and min(n, p) > 0
                and 0 <= int(r["max_indegree"]) <= min(n - 1, edges)
                and 0 <= int(r["shared_edges"]) <= edges and int(r["queued_hops"]) >= 0
                and int(r["degree"]) == int(r["max_indegree"]) and int(r["seed"]) >= 0, f"invalid or duplicate input {i}")
        for k in ("target", "actual", "latency", "work_mi", "bytes", "wait_s", "makespan_s"):
            x = float(r[k])
            require(isfinite(x) and x >= 0 and (k not in ("work_mi", "makespan_s") or x > 0),
                    f"invalid {k} for {i}")
        if r["primary"] == "1":
            require(r["family"] == "join" and r["topology"] in ("direct", "last", "middle")
                    and n == 100 and p == 8 and int(r["degree"]) in (2, 4, 8, 16, 32)
                    and r["arrival"] in ("burst", "spread"), f"invalid primary label {i}")
        cases[i] = r
    require(cases, "empty input catalog")
    rejected = set()
    for r in read(directory, "rejected", REJECTED):
        i = r["case"]
        require(i and r["reason"] and i not in cases and i not in rejected
                and 0 < float(r["target"]) < float(r["actual"]) < inf, "invalid rejection")
        rejected.add(i)
    return cases


def read_audit(directory, cases):
    audit = {}
    for row in read(directory, "audit", AUDIT):
        i, m = row["case"], row["method"]
        key = i, label(m)
        require(i in cases and m in METHODS and key not in audit and row["status"] == "ok",
                f"foreign, duplicate or failed audit {key}")
        v = {k: int(row[k]) for k in COUNTS}
        n, p = int(cases[i]["tasks"]), int(cases[i]["processors"])
        require(min(v.values()) >= 0 and not v["records"]
                and float(row["makespan_s"]) == float(cases[i]["makespan_s"])
                and n <= v["evaluated"] <= v["feasible"] <= n * p
                and v["zero"] + v["numeric"] <= v["evaluated"]
                and v["evaluated"] + v["lower"] + v["capacity"] == v["feasible"]
                and v["subwindow"] <= min(v["capacity"], v["windows"])
                and v["envelopes"] <= v["queries"] and v["multiple"] <= v["shared"],
                f"bad accounting {key}")
        require((m in ("fast", "multi") or not (v["shared"] or v["windows"]))
                and (m in ("single", "multi", "relax") or not (v["feature_ns"] or v["decision_ns"]))
                and (m != "full" or v["feasible"] == v["evaluated"])
                and (m != "lower" or not v["capacity"]), f"unexpected checks {key}")
        audit[key] = v
    require(len(audit) == len(cases) * len(METHODS), "missing audit endpoints")
    for i in cases:
        ref = audit[i, label("lower")]
        for m in METHODS:
            v = audit[i, label(m)]
            require(v["feasible"] == ref["feasible"] and
                    (m == "full" or all(v[k] == ref[k] for k in ("lower", "zero", "hits", "searches"))),
                    f"different lower or routing {i}/{m}")
        for a, b in (("tight", "packed"), ("single", "multi")):
            require(all(audit[i, label(a)][k] == audit[i, label(b)][k]
                        for k in ("evaluated", "numeric", "trial_hops", "envelopes", "queries")),
                    f"changed checks or trials {i}/{a}/{b}")
    return audit


def gate_model():
    # This table is frozen on 6100. No Step 8.6 measurement enters the thresholds.
    tiers = {}
    with (ROOT / "examples/step85/model.csv").open(encoding="ascii", newline="") as f:
        for r in csv.DictReader(f):
            k, b = int(r["stage"]), int(r["bin"])
            n, hits = int(r["n"]), int(r["hits"])
            positive = bool(hits and float(r["gain_ns"]) > 0)
            on, relaxed = n >= 32 and positive, n >= 1 and positive
            require((k, b) not in tiers and 0 <= b < 64 and k in (1, 2)
                    and 0 <= hits <= n and int(r["benefit"]) == on and (k == 1 or not on),
                    "invalid frozen gate")
            tiers[k, b] = n, on, relaxed
    require(len(tiers) == 128, "incomplete gate model")
    return tiers


def observe(v, n, reached, enabled, opportunity, numeric):
    v["all_possible"] += opportunity
    if not reached:
        v["before_gate"] += opportunity
        return
    v["arrived"] += 1
    v["enabled"] += enabled
    v["possible"] += opportunity
    v["hits"] += enabled and opportunity
    v["numeric"] += enabled and numeric
    if n < 32:
        v["thin"] += 1
        v["thin_possible"] += opportunity
        v["thin_hits"] += enabled and opportunity
        v["unseen"] += n == 0
        v["unseen_possible"] += n == 0 and opportunity


def candidate(rows, expected, info, model, masks, gates, counts):
    task, degree = int(rows[0]["task"]), int(rows[0]["indegree"])
    processors = int(info["processors"])
    require(0 <= task < int(info["tasks"]) and 0 <= degree <= int(info["max_indegree"]),
            "bad task or degree")
    best = previous = None
    seen = set()
    for j, row in enumerate(rows):
        p = int(row["processor"])
        eft, lower = float(row["eft_s"]), float(row["lower_s"])
        u = float(row["incumbent_s"]) if row["incumbent_s"] else None
        require(int(row["task"]) == task and int(row["visit"]) == j and int(row["indegree"]) == degree
                and 0 <= p < processors and p not in seen
                and 0 <= lower <= eft and isfinite(eft) and (previous is None or (lower, p) > previous)
                and u == (best[0] if best else None), f"wrong U, order or lower bound {expected}")
        seen.add(p)
        previous = lower, p
        bits = ("lower", "capacity", "tight", "fast", "multi", "relax", "tight_numeric")
        require(all(row[k] in ("0", "1") for k in bits), "invalid screening bit")
        basic, cap, tight, fast, multi, relax, numeric = (int(row[k]) for k in bits)
        shared, b = int(row["shared"]), int(row["bin"])
        require(basic <= cap and basic <= multi <= relax <= tight <= fast and shared >= 0
                and (not (cap or fast) or (u is not None and eft > u))
                and (not basic or lower > nextafter(u, inf))
                and (not numeric or not fast)
                and (fast == tight or shared > 0), f"unsafe cut or hierarchy {expected}")
        if b == -1:
            require(cap == fast == basic, "capacity cut outside optional stage")
        else:
            require(0 <= b < 64 and not basic and u is not None and lower <= u,
                    "optional check before lower bound")
            samples, on1, relaxed = model[1, b]
            n2, on2, _ = model[2, b]
            require(multi == (on1 and tight) and relax == (relaxed and tight),
                    "decision not supported by frozen gate")
            observe(gates["multi", 1], samples, True, on1, tight, numeric)
            observe(gates["relax", 1], samples, True, relaxed, tight, numeric)
            reach2 = on1 and not tight and not numeric
            observe(gates["multi", 2], n2, reach2, reach2 and on2, fast - tight, False)
        # A compact histogram avoids a table of every retained trial for each method.
        masks[(0, basic, cap, tight, tight, fast, multi, multi, relax), degree >= 16, shared >= 1] += 1
        counts["feasible"] += 1
        counts["ties"] += eft == u
        counts["tight_numeric"] += numeric
        # Every cut strictly loses, so the best Full prefix is also each method's U.
        if best is None or (eft, p) < best:
            best = eft, p
    require(all(int(r["winner"]) == best[1] for r in rows), "wrong winner")
    return task, degree


def position_counts(directory, cases, audit):
    model = gate_model()
    masks, gates, counts = defaultdict(Counter), defaultdict(lambda: defaultdict(Counter)), defaultdict(Counter)
    tasks = defaultdict(dict)
    stream = read(directory, "positions", POSITIONS)
    for (i, prefix), block in groupby(stream, lambda row: (row["case"], int(row["prefix"]))):
        require(i in cases and prefix == len(tasks[i]), "unknown, duplicate or missing prefix")
        task, degree = candidate(list(block), (i, prefix), cases[i], model, masks[i], gates[i], counts[i])
        require(task not in tasks[i], "duplicate task")
        tasks[i][task] = degree
    for i, info in cases.items():
        require(len(tasks[i]) == int(info["tasks"]) and sum(tasks[i].values()) == int(info["edges"])
                and max(tasks[i].values()) == int(info["max_indegree"]), f"changed DAG at {i}")
        for j, m in enumerate(METHODS):
            v = audit[i, label(m)]
            require(counts[i]["feasible"] == v["feasible"] and
                    sum(n for (mask, _, _), n in masks[i].items() if not mask[j]) == v["evaluated"],
                    f"trial mismatch {i}/{m}")
        tight, fast = (audit[i, label(m)] for m in ("tight", "fast"))
        require(counts[i]["tight_numeric"] == tight["numeric"]
                and fast["subwindow"] == fast["capacity"] - tight["capacity"]
                and tight["numeric"] == fast["numeric"]
                and tight["capacity"] == gates[i]["multi", 1]["possible"]
                and fast["subwindow"] == gates[i]["multi", 2]["all_possible"],
                f"changed window opportunities {i}")
        baseline = audit[i, label("lower")]["numeric"]
        for m in ("multi", "relax"):
            v = audit[i, label(m)]
            require(v["capacity"] == gates[i][m, 1]["hits"] and
                    v["numeric"] == baseline + gates[i][m, 1]["numeric"], f"changed adaptive actions {i}/{m}")
    return masks, gates, counts


def preflight(directory):
    cases = read_inputs(directory)
    audit = read_audit(directory, cases)
    return cases, audit, position_counts(directory, cases, audit)


def strata(cases, audit):
    groups = defaultdict(list)
    for i, case in cases.items():
        family = case["family"]
        if case["primary"] == "1":
            high = int(case["degree"]) >= 16
            has = "added" if audit[i, label("fast")]["subwindow"] else "no_added"
            for k in ("primary", "high" if high else "low", "degree=" + case["degree"],
                      "seed=" + case["seed"], has):
                groups[k].append(i)
            if high:
                groups["high_" + case["topology"]].append(i)
                groups["high_" + case["arrival"]].append(i)
                groups["high_" + has].append(i)
                if case["topology"] in ("last", "middle"):
                    groups["high_shared"].append(i)
        elif family == "join":
            groups["extension"].append(i)
        if family == "public":
            groups["public"].append(i)
            groups[case["group"]].append(i)
            groups["public_native" if not float(case["target"]) else "public_scaled"].append(i)
        elif family in ("small", "chain"):
            groups[family].append(i)
        if family == "join" and int(case["tasks"]) >= 500:
            groups["large"].append(i)
    return groups


def summarize_gates(group, ids, gates, m, k):
    from summarize_step85 import gate_rates

    v = Counter()
    for i in ids:
        v.update(gates[i][m, k])
    v["cuts"] = v["hits"]
    fields = ("thin", "thin_possible", "thin_hits", "unseen", "unseen_possible", "before_gate")
    return dict(group=group, method=m, level=k, **gate_rates(v),
                **{f: v[f] for f in fields}, thin_missed=v["thin_possible"] - v["thin_hits"])


def gains(group, ids, masks, a, b):
    x, y = METHODS.index(a), METHODS.index(b)
    totals = Counter()
    for i in ids:
        local = Counter()
        for (mask, high, shared), n in masks[i].items():
            local["feasible"] += n
            if not mask[y]:
                local["kept_b"] += n
            if mask[x]:
                if not mask[y]:
                    local["lost"] += n
                continue
            local["kept_a"] += n
            local["added" if mask[y] else "common"] += n
            for suffix, flag in (("high", high), ("shared", shared), ("high_shared", high and shared)):
                if flag:
                    local["eligible_" + suffix] += n
                    if mask[y]:
                        local["added_" + suffix] += n
        for k in ("added", "lost", "eligible_high_shared", "added_high_shared"):
            local[k + "_cases"] = int(local[k] > 0)
        totals.update(local)
    keys = ("feasible", "kept_a", "kept_b", "added", "added_cases", "lost", "lost_cases", "common",
            "eligible_high", "added_high", "eligible_shared", "added_shared",
            "eligible_high_shared", "added_high_shared", "eligible_high_shared_cases", "added_high_shared_cases")
    return dict(group=group, a=a, b=b, n=len(ids), net=totals["added"] - totals["lost"],
                **{k: totals[k] for k in keys})


def summarize(directory):
    cases, audit, (masks, gates, counts) = preflight(directory)
    ids = strata(cases, audit)
    first, second = (read_process(directory, p, cases, audit, pairs=PAIRS, seed_base=SEED) for p in (1, 2))
    details = {}
    for i in cases:
        for a, b in PAIRS:
            key = i, a, b
            row = per_case(key, first[key], second[key], audit)
            samples = [*first[key].values(), *second[key].values()]
            for k, name in ((1, "a_ns"), (2, "b_ns")):
                row[name] = median(r[k] for r in samples) if row["status"] == "ok" else None
            details[key] = row

    groups, work, decisions, changes = [], [], [], []
    for g, instances in ids.items():
        for a, b in PAIRS:
            rows = [details[i, a, b] for i in instances]
            valid = [r for r in rows if r["status"] == "ok"]
            stats = per_group(g, a, b, rows)
            stats["n_bases"] = len({cases[r["case"]]["group"] for r in valid})
            for name in ("a_ns", "b_ns"):
                stats["median_" + name] = median(r[name] for r in valid) if valid else None
            groups.append(stats)
        for m in METHODS:
            totals = {k: (max if k == "peak_bytes" else sum)(audit[i, label(m)][k] for i in instances)
                      for k in COUNTS}
            work.append(dict(group=g, method=m, n=len(instances), **totals,
                             ties=sum(counts[i]["ties"] for i in instances)))
        for m, k in (("multi", 1), ("multi", 2), ("relax", 1)):
            decisions.append(summarize_gates(g, instances, gates, m, k))
        changes.extend(gains(g, instances, masks, a, b) for a, b in CONTRASTS)
    return dict(cases=list(details.values()), groups=groups, work=work, gains=changes, gates=decisions)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    result = summarize(args.input)
    args.output.mkdir(parents=True, exist_ok=False)
    for name, rows in result.items():
        with (args.output / f"{name}.csv").open("x", encoding="ascii", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
    print("input comparisons", len(result["cases"]), "excluded",
          sum(r["status"] != "ok" for r in result["cases"]))


if __name__ == "__main__":
    main()
