"""Rebuild Step 8.4 fixed-order window ablations from paired development runs."""
import argparse
import csv
from itertools import product
from math import isfinite
from pathlib import Path

from summarize_step82 import (METHODS as ORIGINAL, OUTPUTS, ROUTING, development, per_case,
                              per_group, read, read_process, require, strata)
from verify_step82 import trial_table


NEW = ("tight", "suffix", "limited", "fast", "prop", "propfast")
METHODS = ORIGINAL + NEW
VARIANTS = tuple(product(METHODS, OUTPUTS, ROUTING))
CONTRASTS = (
    ("full", "capacity"), *(("full", b) for b in NEW),
    ("ordered", "fast"), ("lower", "fast"), ("capacity", "fast"), ("slot", "fast"),
    ("capacity", "tight"), ("slot", "tight"), ("tight", "suffix"), ("suffix", "limited"),
    ("limited", "fast"), ("tight", "fast"), ("tight", "prop"), ("prop", "propfast"),
    ("fast", "propfast"),
)
PAIRS = [(f"{a}.{o}.{r}", f"{b}.{o}.{r}") for o, r in product(OUTPUTS, ROUTING)
         for a, b in CONTRASTS]
GROUPS = ("primary", "A", "B", "C")
# Untimed comparisons are allowed only for the sets of retained positions.
COMPARISONS = (("capacity", "slot"), *product(("capacity", "slot"), NEW),
               *(("tight", b) for b in NEW[1:]), ("suffix", "limited"), ("suffix", "fast"),
               ("limited", "fast"), ("lower", "tight"), ("prop", "propfast"),
               ("fast", "propfast"))
AUDIT = ("case,method,output,routing,feasible,evaluated,records,lower,capacity,slot,zero,numeric,"
         "subwindow,envelopes,windows,queries,peak_bytes,ambiguous,shared,multiple,propagations,"
         "delayed,searches,hits,trial_hops,tasks,reservations,hops,makespan_s,status")
COUNTS = AUDIT.split(",")[4:-2]
EXTRA = COUNTS[COUNTS.index("subwindow"):COUNTS.index("searches")]


def read_audit(directory, cases):
    audit = {}
    for row in read(directory, "audit", AUDIT):
        i = row["case"]
        m, o, r = variant = row["method"], row["output"], row["routing"]
        key = i, ".".join(variant)
        require(i in cases and variant in VARIANTS and key not in audit and row["status"] == "ok",
                f"foreign, duplicate or failed audit {key}")
        v = {k: int(row[k]) for k in COUNTS}
        n, p = int(cases[i]["tasks"]), int(cases[i]["processors"])
        end = float(row["makespan_s"])
        require(min(v.values()) >= 0 and v["tasks"] == n and isfinite(end) and end > 0 and
                n <= v["evaluated"] <= v["feasible"] <= n * p and
                v["zero"] + v["numeric"] <= v["evaluated"] and
                v["records"] == (v["evaluated"] if o == "detail" else 0) and
                sum(v[k] for k in ("evaluated", "lower", "capacity", "slot")) == v["feasible"]
                and v["trial_hops"] >= v["hops"] and (r == "cache" or not v["hits"]),
                f"audit accounting {key}")
        # A subwindow cut is included in capacity and never counts a second time.
        require(v["subwindow"] <= min(v["capacity"], v["windows"]) and
                v["envelopes"] <= v["queries"] and v["multiple"] <= v["shared"] and
                v["delayed"] <= v["propagations"] and
                (m in NEW or not any(v[k] for k in EXTRA)) and
                (m == "slot" or not v["slot"]) and
                (m in ("prop", "propfast") or not v["propagations"]) and
                (m not in ("tight", "prop") or not v["windows"]),
                f"window accounting {key}")
        audit[key] = dict(v, makespan_s=end)
    require(len(audit) == len(cases) * len(VARIANTS), "missing audit variants")
    for i in cases:
        check_variants(i, audit)
    return audit


def check_variants(i, audit):
    slot = audit[i, "slot.light.cold"]
    for m, o, r in VARIANTS:
        key = i, f"{m}.{o}.{r}"
        v = audit[key]
        ref = audit[i, f"{m}.light.cold"]
        require(all(v[k] == ref[k] for k in v if k not in ("records", "searches", "hits"))
                and v["searches"] + v["hits"] == ref["searches"] and
                v["searches"] == audit[i, f"{m}.light.{r}"]["searches"],
                f"output or routing changed work {key}")
        require(all(v[k] == slot[k] for k in ("feasible", "makespan_s", "reservations", "hops"))
                and (m == "full" or all(v[k] == audit[i, f"slot.light.{r}"][k]
                                        for k in ("searches", "hits"))),
                f"replay or path mismatch {key}")
        if m in ORIGINAL:
            require(all(v[k] == (slot[k] if level <= ORIGINAL.index(m) else 0)
                        for level, k in enumerate(ORIGINAL[2:], 2)), f"original pruning mismatch {key}")
        else:
            require(v["lower"] == slot["lower"], f"changed first-level cuts {key}")


def retained(directory, cases, audit):
    trials = trial_table(directory, cases, audit, methods=METHODS)
    for i, case in cases.items():
        full = trials[i, "full"]
        order = list(dict.fromkeys(t for t, p in full))
        require(len(order) == int(case["tasks"]), f"incomplete Full {i}")
        for m in METHODS:
            kept = trials[i, m]
            require(list(dict.fromkeys(t for t, p in kept)) == order and
                    all(full.get(k) == value for k, value in kept.items()),
                    f"changed task order or trial {i}/{m}")
        require(full == trials[i, "ordered"] and
                trials[i, "slot"].keys() <= trials[i, "capacity"].keys() <= trials[i, "lower"].keys(),
                f"changed original hierarchy {i}")
    return trials


def gains(group, ids, a, b, trials):
    # Compare individual (task, processor) keys. Opposite changes can cancel
    # in the evaluated count, especially between two different single windows.
    feasible = kept_a = kept_b = added = lost = added_cases = lost_cases = common = 0
    for i in ids:
        left, right = trials[i, a].keys(), trials[i, b].keys()
        forward, reverse = len(left - right), len(right - left)
        feasible += len(trials[i, "full"])
        kept_a += len(left)
        kept_b += len(right)
        added += forward
        lost += reverse
        added_cases += forward > 0
        lost_cases += reverse > 0
        common += len(left & right)
    return dict(group=group, a=a, b=b, n=len(ids), feasible=feasible,
                kept_a=kept_a, kept_b=kept_b, added=added, added_cases=added_cases,
                lost=lost, lost_cases=lost_cases, net=added - lost, common=common)


def summarize(directory, *, cases=None, audit=None, trials=None):
    if cases is None:
        cases = development()
    if audit is None:
        audit = read_audit(directory, cases)
    if trials is None:
        trials = retained(directory, cases, audit)
    first, second = (read_process(directory, p, cases, audit, pairs=PAIRS, seed_base=8406100)
                     for p in (1, 2))
    details = {}
    for i in cases:
        for a, b in PAIRS:
            key = i, a, b
            details[key] = per_case(key, first[key], second[key], audit)
    subsets = strata(cases, audit)
    groups = [per_group(group, a, b, [details[i, a, b] for i in ids])
              for group, ids in subsets.items() for a, b in PAIRS]
    work = []
    for g, m, r in product(GROUPS, METHODS, ROUTING):
        rows = [audit[i, f"{m}.light.{r}"] for i in subsets[g]]
        totals = {k: (max if k == "peak_bytes" else sum)(v[k] for v in rows) for k in COUNTS}
        work.append(dict(group=g, method=m, routing=r, n=len(rows), **totals))
    delta = [gains(g, subsets[g], a, b, trials) for g in GROUPS for a, b in COMPARISONS]
    return dict(cases=list(details.values()), groups=groups, work=work, gains=delta)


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
