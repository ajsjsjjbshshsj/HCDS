"""Build Step 8.8 paper tables from both locked Step 8.7 archives. No new timings."""
import argparse
import csv
import gzip
from itertools import zip_longest

import holdout_opportunities
import step87
from freeze87 import BASE, ROOT, rows
from statistics87 import strata
from summarize_step82 import require


OUTPUT = ROOT / "docs/step88/data"
BUILDS = ("msvc", "gcc")
FAMILIES = ("primary", "target", "small", "large", "montage", "seismology")
PARTITION = tuple(g for g in FAMILIES if g != "target")


def index(records, *keys):
    result = {}
    for row in records:
        key = tuple(row[k] for k in keys)
        require(key not in result, f"duplicate key {key}")
        result[key] = row
    return result


def check_builds(left, right):
    """Compare deterministic fields. Window scratch bytes depend on vector capacity."""
    for name in ("dag.txt", "positions.csv", "positions_controls.csv",
                 "positions_slot.csv", "replay.txt"):
        with gzip.open(left / (name + ".gz")) as a, gzip.open(right / (name + ".gz")) as b:
            while True:
                block = a.read(1 << 20)
                require(block == b.read(1 << 20), "cross-build mismatch in " + name)
                if not block:
                    break
    def stable(row):
        return {k: v for k, v in row.items() if k not in ("feature_ns", "decision_ns", "check_ns", "peak_bytes")}

    for name in ("inputs", "audit", "controls", "work", "gains", "gates", "opportunities"):
        a, b = (rows(d / (name + ".csv")) for d in (left, right))
        for i, (x, y) in enumerate(zip_longest(a, b), start=1):
            require(x and y and stable(x) == stable(y), f"cross-build mismatch in {name} row {i}")


def group_cases(inputs):
    groups = strata(inputs)
    # Target is nested in primary. Derive all from unique case keys, never by adding six rows.
    disjoint = [i for g in PARTITION for i in groups[g]]
    require(sorted(disjoint) == sorted(inputs) and set(groups["target"]) <= set(groups["primary"]),
            "overlap or gaps in configuration partition")
    return {**{g: groups[g] for g in FAMILIES}, "all": sorted(inputs)}


def counts(directory):
    inputs = {r["case"]: r for r in rows(directory / "inputs.csv")}
    audit = index(rows(directory / "audit.csv"), "case", "method")
    opp = {r["case"]: r for r in rows(directory / "opportunities.csv")}
    gains = index(rows(directory / "gains.csv"), "group", "a", "b")
    decisions = index(rows(directory / "gates.csv"), "group", "method", "level")
    workloads, gates = [], []
    for g, names in group_cases(inputs).items():
        def total(method, key="evaluated"):
            return sum(int(audit[i, method][key]) for i in names)

        def count(key):
            return sum(int(opp[i][key]) for i in names)

        def gate(method, level, key):
            parts = PARTITION if g == "all" else (g,)
            return sum(int(decisions[p, method, level][key]) for p in parts)

        work = dict(group=g, n=len(names), n_bases=len({inputs[i]["group"] for i in names}),
                    feasible=total("full"), tight=total("tight"), fast=total("fast"),
                    added=count("added"), lost=count("lost"),
                    added_cases=sum(int(opp[i]["added"]) > 0 for i in names),
                    windows=total("fast", "windows"), tight_queries=total("tight", "queries"),
                    fast_queries=total("fast", "queries"), tight_trial_hops=total("tight", "trial_hops"),
                    fast_trial_hops=total("fast", "trial_hops"), ties=count("ties"),
                    prefixes=sum(int(inputs[i]["tasks"]) for i in names),
                    lower=total("lower"), capacity=total("capacity"), multi=total("multi"))
        require(work["tight"] - work["fast"] == work["added"] and work["lost"] == 0,
                "non-nested tight/fast decisions in " + g)
        if g != "all":
            pair = gains[g, "tight", "fast"]
            require(all(work[k] == int(pair[k]) for k in ("n", "feasible", "added", "lost", "added_cases")),
                    "workload mismatch in " + g)
        workloads.append(work)

        stats = dict(group=g, arrived=count("arrived"), enabled=count("enabled"),
                     possible=count("possible"), hits=count("hits"), missed=count("missed"),
                     thin=gate("multi", "1", "thin"), thin_missed=count("thin_missed"),
                     unseen=gate("multi", "1", "unseen"), unseen_missed=count("unseen_missed"),
                     relax_missed=count("relax_missed"), second_arrived=gate("multi", "2", "arrived"),
                     second_enabled=count("on2"), before_gate=count("before_gate"),
                     reached_missed=count("reached_missed"), relax_enabled=gate("relax", "1", "enabled"))
        require(stats["possible"] - stats["hits"] == stats["missed"] == work["multi"] - work["tight"]
                and stats["second_arrived"] == stats["enabled"] - stats["hits"]
                and stats["second_enabled"] == 0
                and stats["before_gate"] + stats["reached_missed"] == work["added"],
                "inconsistent opportunity counts in " + g)
        gates.append(stats)
    return workloads, gates


def limits(row, small):
    require(row["missing"] == small["missing"] == "0", "incomplete paired result")
    ok = float(small["median_ratio"]) >= 1 / 1.05 and float(small["worst_ratio"]) >= 1 / 1.20
    main = row["confirmatory"] == "1"
    passed = int(float(row["adjusted_low"]) > 1 and ok) if main else ""
    return dict(small_median=small["median_ratio"], small_worst=small["worst_ratio"],
                small_ok=int(ok), passes=passed)


def contrasts(build, directory):
    groups = index(rows(directory / "groups.csv"), "group", "a", "b")
    records = []
    for (g, left, right), row in groups.items():
        require(left.endswith(".light.cache") and right.endswith(".light.cache"), "timing mode changed")
        fields = ("n n_bases better equal worse median_ratio ci_low ci_high adjusted_low adjusted_high "
                  "median_a_ns median_b_ns median_delta_ns worst_case worst_ratio worst_loss_case "
                  "worst_loss_ns confirmatory median_ab median_ba median_p1 median_p2 order_flip process_flip")
        records.append(dict(build=build, group=g, a=left.removesuffix(".light.cache"),
                            b=right.removesuffix(".light.cache"),
                            **{k: row[k] for k in fields.split()},
                            **limits(row, groups["small", left, right]),
                            **{k: row[k] for k in ("ratio_q1", "ratio_q3", "missing", "below_resolution")}))
    return records


def regressions(main):
    """Union of worst witnesses for either build. Show each case on both builds."""
    witnesses = sorted({(r["group"], r["a"], r["b"], r[k]) for r in main
                        for k in ("worst_case", "worst_loss_case") if r[k]})
    tests = index(main, "build", "group", "a", "b")
    result = []
    for build in BUILDS:
        directory = BASE / build
        audit = index(rows(directory / "audit.csv"), "case", "method")
        cases = index(rows(directory / "cases.csv"), "case", "a", "b")
        inputs = {r["case"]: r for r in rows(directory / "inputs.csv")}
        for g, a, b, i in witnesses:
            row = cases[i, a + ".light.cache", b + ".light.cache"]
            test = tests[build, g, a, b]
            result.append(dict(build=build, group=g, a=a, b=b, case=i,
                               worst_relative=int(i == test["worst_case"]),
                               worst_absolute=int(i == test["worst_loss_case"]),
                               **{k: row[k] for k in ("a_ns", "b_ns", "ratio", "delta_ns", "ab", "ba", "p1", "p2")},
                               tasks=inputs[i]["tasks"], degree=inputs[i]["degree"],
                               a_trials=audit[i, a]["evaluated"], b_trials=audit[i, b]["evaluated"],
                               tight=audit[i, "tight"]["evaluated"], fast=audit[i, "fast"]["evaluated"],
                               windows=audit[i, "fast"]["windows"], tight_queries=audit[i, "tight"]["queries"],
                               fast_queries=audit[i, "fast"]["queries"]))
    return result


def tables():
    comparisons = []
    for build in BUILDS:
        directory = BASE / build
        step87.verify(directory, sources=True)
        # The frozen verifier reproduces its historical tables. Only the corrected table
        # independently rebuilt from positions is used for the paper's per-case counts.
        require(holdout_opportunities.rebuild(directory) == rows(directory / "opportunities.csv"),
                "corrected opportunities changed in " + build)
        comparisons.extend(contrasts(build, directory))
    check_builds(*(BASE / b for b in BUILDS))
    work, gates = counts(BASE / BUILDS[0])
    main = [r for r in comparisons if r["confirmatory"] == "1"]
    require(len(main) == 8 and len(comparisons) == 216, "incomplete comparison family")
    return dict(main=main, workload=work, contrasts=comparisons, gates=gates, regressions=regressions(main))


def export(path, records, check):
    if check:
        expected = [{k: str(v) for k, v in r.items()} for r in records]
        actual = rows(path)
        require(actual == expected and list(actual[0]) == list(expected[0]), "stale table " + path.name)
    else:
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("w", encoding="ascii", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=list(records[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(records)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify the paper CSV files without writing")
    args = parser.parse_args()
    for name, records in tables().items():
        export(OUTPUT / (name + ".csv"), records, args.check)
        print("checked" if args.check else "wrote", name + ".csv", len(records), "rows")
