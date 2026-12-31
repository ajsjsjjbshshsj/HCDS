"""Rebuild Step 8.5 paired timings and conditional gate statistics."""
import argparse
from collections import Counter, defaultdict
import csv
from itertools import product
from math import isfinite
from pathlib import Path

from summarize_step82 import (METHODS as ORIGINAL, OUTPUTS, ROUTING, development, per_case,
                              per_group, read, read_process, require, strata)
from summarize_step84 import AUDIT as WINDOW_AUDIT, COUNTS, EXTRA, gains
from verify_step82 import trial_table


POLICIES = ("single", "multi", "pressure", "predict", "always", "never", "reverse", "random", "shadow")
METHODS = ORIGINAL + ("tight", "fast") + POLICIES
VARIANTS = tuple(product(METHODS, OUTPUTS, ROUTING))
CONTRASTS = (
    ("full", "capacity"), *(("full", m) for m in POLICIES), ("lower", "multi"),
    ("capacity", "multi"), ("capacity", "single"), ("tight", "single"),
    ("fast", "multi"), ("tight", "fast"), ("single", "multi"), ("pressure", "multi"),
    ("predict", "multi"), ("lower", "never"), ("fast", "always"),
    ("ordered", "shadow"), ("ordered", "multi"), ("slot", "multi"),
    ("reverse", "multi"), ("random", "multi"),
)
PAIRS = [(f"{a}.{o}.{r}", f"{b}.{o}.{r}") for o, r in product(OUTPUTS, ROUTING)
         for a, b in CONTRASTS]
GROUPS = ("primary", "A", "B", "C", "small", "seed=6100", "seed=6101")
PROFILE = ("feature_ns", "decision_ns", "pressure_ns", "check_ns")
AUDIT = WINDOW_AUDIT.removesuffix("status") + ",".join(PROFILE) + ",status"
POSITIONS = ("case,method,prefix,task,processor,visit,winner,incumbent_s,lower_s,eft_s,"
             "bin1,on1,hit1,bin2,on2,hit2,numeric")


def read_audit(directory, cases):
    audit = {}
    for row in read(directory, "audit", AUDIT):
        i = row["case"]
        m, o, r = variant = row["method"], row["output"], row["routing"]
        key = i, ".".join(variant)
        require(i in cases and variant in VARIANTS and key not in audit and row["status"] == "ok",
                f"foreign, duplicate or failed audit {key}")
        v = {k: int(row[k]) for k in (*COUNTS, *PROFILE)}
        n, p = int(cases[i]["tasks"]), int(cases[i]["processors"])
        end = float(row["makespan_s"])
        require(min(v.values()) >= 0 and v["tasks"] == n and 0 < end and isfinite(end)
                and n <= v["evaluated"] <= v["feasible"] <= n * p
                and v["zero"] + v["numeric"] <= v["evaluated"]
                and v["records"] == (v["evaluated"] if o == "detail" else 0)
                and sum(v[k] for k in ("evaluated", "lower", "capacity", "slot")) == v["feasible"]
                and v["trial_hops"] >= v["hops"] and (r == "cache" or not v["hits"]),
                f"audit accounting {key}")
        require(v["subwindow"] <= min(v["capacity"], v["windows"]) and
                v["envelopes"] <= v["queries"] and v["multiple"] <= v["shared"] and
                not (v["delayed"] or v["propagations"]) and (m == "slot" or not v["slot"])
                and (m not in ORIGINAL or not any(v[k] for k in EXTRA))
                and (m not in ("tight", "single", "never") or not v["windows"])
                and (m == "pressure" or not v["pressure_ns"]), f"window accounting {key}")
        audit[key] = dict(v, makespan_s=end)
    require(len(audit) == len(cases) * len(VARIANTS), "missing audit variants")
    for i in cases:
        slot = audit[i, "slot.light.cold"]
        for m, o, r in VARIANTS:
            v = audit[i, f"{m}.{o}.{r}"]
            ref = audit[i, f"{m}.light.cold"]
            # Inner timers run only in the profiling pass, and need not repeat.
            require(all(v[k] == ref[k] for k in COUNTS if k not in ("records", "searches", "hits"))
                    and v["searches"] + v["hits"] == ref["searches"]
                    and v["searches"] == audit[i, f"{m}.light.{r}"]["searches"]
                    and all(v[k] == slot[k] for k in ("feasible", "makespan_s", "reservations", "hops"))
                    and (m == "full" or all(v[k] == audit[i, f"slot.light.{r}"][k]
                                            for k in ("searches", "hits"))),
                    f"replay or work mismatch {i}/{m}/{o}/{r}")
            if m in ORIGINAL:
                require(all(v[k] == (slot[k] if level <= ORIGINAL.index(m) else 0)
                            for level, k in enumerate(ORIGINAL[2:], 2)), f"original pruning mismatch {i}")
            elif m == "shadow":
                require(v["evaluated"] == v["feasible"], "shadow must keep all trials")
            else:
                require(v["lower"] == slot["lower"], f"changed first-level cuts {i}/{m}")
    return audit


def retained(directory, cases, audit):
    trials = trial_table(directory, cases, audit, methods=METHODS)
    for i, case in cases.items():
        full = trials[i, "full"]
        order = list(dict.fromkeys(t for t, p in full))
        require(len(order) == int(case["tasks"]), f"incomplete Full {i}")
        for m in METHODS:
            kept = trials[i, m]
            require(list(dict.fromkeys(t for t, p in kept)) == order and
                    all(full.get(k) == v for k, v in kept.items()), f"changed trial {i}/{m}")
        lower = trials[i, "lower"]
        require(full == trials[i, "ordered"] == trials[i, "shadow"] and
                lower == trials[i, "never"] and trials[i, "fast"] == trials[i, "always"]
                and trials[i, "slot"].keys() <= trials[i, "capacity"].keys() <= lower.keys()
                and trials[i, "fast"].keys() <= trials[i, "tight"].keys() <= lower.keys(),
                f"changed trial hierarchy {i}")
        for m in POLICIES:
            if m != "shadow":
                minimum = trials[i, "tight" if m == "single" else "fast"]
                require(minimum.keys() <= trials[i, m].keys() <= lower.keys(),
                        f"new or misplaced adaptive cut {i}/{m}")
    return trials


def observe(v, reached, enabled, opportunity, numeric, shadow):
    # Count every fixed-policy opportunity once. A skipped first stage can
    # prevent arrival at the second, so retain both conditional and global rates.
    v["all_possible"] += opportunity
    if reached:
        v["arrived"] += 1
        v["enabled"] += enabled
        v["possible"] += opportunity
        v["hits"] += enabled and opportunity
        v["cuts"] += enabled and opportunity and not shadow
        v["numeric"] += numeric


def gate_rates(v):
    def rate(n, d):
        return n / d if d else None

    reached, enabled, possible, hits, all_possible = (v[k] for k in
        ("arrived", "enabled", "possible", "hits", "all_possible"))
    return dict(arrived=reached, enabled=enabled, possible=possible, hits=hits,
                cuts=v["cuts"], numeric=v["numeric"], false_enabled=enabled - hits,
                missed=possible - hits, all_possible=all_possible, all_missed=all_possible - hits,
                enable_rate=rate(enabled, reached), hit_rate=rate(hits, enabled),
                false_rate=rate(enabled - hits, enabled), miss_rate=rate(possible - hits, possible),
                all_miss_rate=rate(all_possible - hits, all_possible))


def position_counts(directory, cases, trials, audit, reference=None):
    counts = defaultdict(Counter)
    visits = defaultdict(dict)
    for row in read(directory, "positions", POSITIONS):
        i, m = row["case"], row["method"]
        key = int(row["task"]), int(row["processor"])
        require(i in cases and m in POLICIES and key in trials[i, "lower"]
                and key not in visits[i, m], f"invalid or duplicate visit {i}/{m}/{key}")
        fields = "on1", "hit1", "on2", "hit2", "numeric"
        require(all(row[k] in ("0", "1") for k in fields), "invalid decision bit")
        on1, hit1, on2, hit2, fallback = (int(row[k]) for k in fields)
        b1, b2 = int(row["bin1"]), int(row["bin2"])
        reached = m != "single" and on1 and not hit1 and not fallback
        require(0 <= b1 < 64 and (b2 == b1 if reached else b2 == -1 and not on2)
                and (not fallback or (on1 and not hit1 and not hit2)), "invalid gate path")
        tight, fast = trials[i, "tight"], trials[i, "fast"]
        require(hit1 == (key not in tight) and hit2 == (key in tight and key not in fast),
                f"changed opportunity label {i}/{m}/{key}")
        eft = float(row["eft_s"])
        u, bound = float(row["incumbent_s"]), float(row["lower_s"])
        require(0 <= bound <= u < float("inf") and bound <= eft == trials[i, "full"][key][2]
                and (not (hit1 or hit2) or eft > u), "unsafe position")
        ident = tuple(int(row[k]) for k in ("prefix", "visit", "winner")) + (u, bound, eft)
        if reference is not None:
            require(reference[i].get(key) == ident, f"wrong incumbent or visit {i}/{m}/{key}")
        visits[i, m][key] = ident, b1, on1, b2, on2, fallback
        cut = m != "shadow" and ((on1 and hit1) or (on2 and hit2))
        require(cut == (key not in trials[i, m]), f"unsubstantiated cut {i}/{m}/{key}")
        if m in ("always", "never"):
            require(on1 == (m == "always") and on2 == bool(reached), "bad forced gate")
        observe(counts[i, m, 1], True, on1, hit1, fallback, m == "shadow")
        if m != "single":
            observe(counts[i, m, 2], reached, on2, hit2, 0, m == "shadow")

    for i in cases:
        ref = visits[i, "multi"]
        if reference is not None:
            require(ref.keys() == reference[i].keys(), f"incomplete fixed visits {i}")
        require(visits[i, "shadow"] == ref, f"shadow decisions differ {i}")
        for k in EXTRA:
            if k != "subwindow":
                require(audit[i, "multi.light.cold"][k] == audit[i, "shadow.light.cold"][k],
                        f"shadow check workload differs {i}/{k}")
        for m in POLICIES:
            rows = visits[i, m]
            require(rows.keys() == ref.keys(), f"missing visits {i}/{m}")
            for k, v in rows.items():
                other = ref[k]
                require(v[:2] == other[:2], f"changed prefix or bin {i}/{m}/{k}")
                if m in ("single", "reverse"):
                    require((v[2] == other[2]) == (m == "single"), f"wrong first gate {i}/{m}/{k}")
            a, b = counts[i, m, 1], counts[i, m, 2]
            planned = audit[i, m + ".light.cold"]
            require(a["all_possible"] == audit[i, "tight.light.cold"]["capacity"]
                    and (m == "single" or b["all_possible"] == audit[i, "fast.light.cold"]["subwindow"])
                    and a["cuts"] + b["cuts"] == planned["capacity"]
                    and b["cuts"] == planned["subwindow"]
                    and planned["numeric"] == audit[i, "lower.light.cold"]["numeric"] + a["numeric"],
                    f"unreconciled gate counts {i}/{m}")
    return counts


def subsets(cases, audit):
    groups = strata(cases, audit)
    for i in groups["primary"]:
        if int(cases[i]["tasks"]) <= 24:
            groups["small"].append(i)
        groups["seed=" + cases[i]["seed"]].append(i)
        for name, a, b in (("no_single", "lower", "tight"), ("no_multi", "tight", "fast"),
                           ("no_adaptive", "lower", "multi")):
            if audit[i, a + ".light.cold"]["evaluated"] == audit[i, b + ".light.cold"]["evaluated"]:
                groups[name].append(i)
    return groups


def summarize(directory, *, cases=None, audit=None, trials=None, reference=None):
    if cases is None:
        cases = development()
    if audit is None:
        audit = read_audit(directory, cases)
    if trials is None:
        trials = retained(directory, cases, audit)
    gates = position_counts(directory, cases, trials, audit, reference)
    first, second = (read_process(directory, p, cases, audit, pairs=PAIRS, seed_base=8506100)
                     for p in (1, 2))
    details = {}
    for i in cases:
        for a, b in PAIRS:
            key = i, a, b
            details[key] = per_case(key, first[key], second[key], audit)
    ids = subsets(cases, audit)
    groups = [per_group(g, a, b, [details[i, a, b] for i in instances])
              for g, instances in ids.items() for a, b in PAIRS]
    work, decisions = [], []
    for g, m, r in product(GROUPS, METHODS, ROUTING):
        rows = [audit[i, f"{m}.light.{r}"] for i in ids[g]]
        if rows:
            totals = {k: (max if k == "peak_bytes" else sum)(v[k] for v in rows)
                      for k in (*COUNTS, *PROFILE)}
            work.append(dict(group=g, method=m, routing=r, n=len(rows), **totals))
    for g, m, k in product(GROUPS, POLICIES, (1, 2)):
        if ids[g] and (m != "single" or k == 1):
            totals = sum((gates[i, m, k] for i in ids[g]), Counter())
            decisions.append(dict(group=g, method=m, level=k, **gate_rates(totals)))
    changes = [gains(g, ids[g], a, b, trials) for g in GROUPS if ids[g] for a, b in CONTRASTS]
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
