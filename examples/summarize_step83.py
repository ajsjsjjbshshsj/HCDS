"""Validate Step 8.3 development runs and rebuild paired times and work counts."""
import argparse
import csv
from itertools import product
from math import isfinite
from pathlib import Path

from summarize_step82 import (METHODS as ORIGINAL, OUTPUTS, ROUTING, development,
                              per_case, per_group, read, read_process, require, strata)


NEW = ("basis", "pre", "stop", "both")
METHODS = ORIGINAL + NEW
VARIANTS = tuple(product(METHODS, OUTPUTS, ROUTING))
CONTRASTS = (
    ("full", "capacity"), ("full", "both"), ("ordered", "both"), ("lower", "both"),
    ("capacity", "basis"), ("capacity", "both"), ("slot", "both"),
    ("basis", "pre"), ("basis", "stop"), ("pre", "both"), ("stop", "both"),
    ("full", "basis"), ("full", "pre"), ("full", "stop"),
)
PAIRS = (
    [(f"{a}.{o}.{r}", f"{b}.{o}.{r}") for o, r in product(OUTPUTS, ROUTING)
     for a, b in CONTRASTS]
    + [(f"{m}.{o}.cold", f"{m}.{o}.cache") for o in OUTPUTS
       for m in ("full", "capacity", "basis", "pre", "stop", "both")]
)
AUDIT = ("case,method,output,routing,feasible,evaluated,records,lower,capacity,slot,zero,numeric,"
         "pre,stop,unsafe,memory,unreachable,queries,searches,hits,entries,cache_build_ns,"
         "prepared_hops,trial_hops,partial_hops,tasks,reservations,hops,makespan_s,status")
COUNTS = AUDIT.split(",")[4:-2]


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
                v["feasible"] + v["memory"] + v["unreachable"] == n * p and
                n <= v["evaluated"] and v["numeric"] + v["zero"] <= v["evaluated"] and
                v["records"] == (v["evaluated"] if o == "detail" else 0) and
                sum(v[k] for k in ("evaluated", "lower", "capacity", "slot", "pre", "stop"))
                == v["feasible"], f"audit accounting {key}")
        require(v["queries"] == v["searches"] + v["hits"] and
                (v["entries"] == v["searches"] if r == "cache" else
                 v["entries"] == v["hits"] == v["cache_build_ns"] == 0),
                f"cache accounting {key}")
        require((m in ("pre", "both") or not v["pre"]) and
                (m in ("stop", "both") or not v["stop"]) and
                (m == "slot" or not v["slot"]), f"disabled check {key}")
        require(v["unsafe"] <= v["zero"] + v["numeric"] and (m in NEW or not v["unsafe"])
                and (v["stop"] <= v["partial_hops"] if v["stop"] else not v["partial_hops"])
                and v["partial_hops"] + v["hops"] <= v["trial_hops"]
                and (not v["prepared_hops"] if m == "full" else v["unsafe"] or
                     v["trial_hops"] + v["stop"] <= v["prepared_hops"]),
                f"fallback or hop accounting {key}")
        audit[key] = dict(v, makespan_s=end)
    require(len(audit) == len(cases) * len(VARIANTS), "missing audit variants")
    for i in cases:
        check_variants(i, audit)
    return audit


def check_variants(i, audit):
    full = audit[i, "full.light.cold"]
    slot = audit[i, "slot.light.cold"]
    for m, o, r in VARIANTS:
        key = i, f"{m}.{o}.{r}"
        v = audit[key]
        require(all(v[k] == full[k] for k in ("feasible", "memory", "unreachable",
                                              "makespan_s", "reservations", "hops")),
                f"replay or feasibility mismatch {key}")
        # Only the number of retained records and cache insertion times may
        # change between outputs. Cache reuse cannot change scheduling work.
        light = audit[i, f"{m}.light.{r}"]
        cold = audit[i, f"{m}.light.cold"]
        require(all(v[k] == light[k] for k in COUNTS if k not in ("records", "cache_build_ns"))
                and all(light[k] == cold[k] for k in COUNTS
                        if k not in ("entries", "searches", "hits", "cache_build_ns")),
                f"output or routing changed work {key}")
        if m in ORIGINAL:
            require(all(v[k] == (slot[k] if level <= ORIGINAL.index(m) else 0)
                        for level, k in enumerate(ORIGINAL[2:], 2)),
                    f"original pruning mismatch {key}")


def summarize(directory):
    cases = development()
    audit = read_audit(directory, cases)
    first, second = (read_process(directory, p, cases, audit, pairs=PAIRS, seed_base=8306100)
                     for p in (1, 2))
    details = {}
    for i in cases:
        for a, b in PAIRS:
            key = i, a, b
            details[key] = per_case(key, first[key], second[key], audit)
    subsets = strata(cases, audit)
    groups = [per_group(group, a, b, [details[i, a, b] for i in ids])
              for group, ids in subsets.items() for a, b in PAIRS]
    # Count each case once per method and route. Timing repetitions and
    # detailed output are redundant for measuring actual scheduler work.
    work = []
    for g, m, r in product(("primary", "A", "B", "C"), METHODS, ROUTING):
        rows = [audit[i, f"{m}.light.{r}"] for i in subsets[g]]
        work.append(dict(group=g, method=m, routing=r, n=len(rows),
                         **{k: sum(v[k] for v in rows) for k in COUNTS}))
    return dict(cases=list(details.values()), groups=groups, work=work)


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
