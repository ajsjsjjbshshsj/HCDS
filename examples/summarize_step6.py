"""Validate Step 6 records and regenerate the paired summaries with Python 3.10+."""
import argparse
import csv
from collections import Counter, defaultdict
from math import isclose, isfinite
from pathlib import Path
from statistics import median, quantiles

ROOT = Path(__file__).resolve().parent / "step6"
RULES = ("joint", "x_only", "j_only", "planned", "no_slots", "shared")
PRUNED = ("ordered", "lower", "capacity", "slot")
STATIC = ("full", "fcfs", "heft", "cpop", "no_queue", "topo", *RULES, *PRUNED)
METHODS = (*STATIC, "strict")
REASONS = ("eligibility", "hops", "idle", "multiple", "join", "equal_request", "no_flip",
           "infeasible", "conflict", "overflow", "tie", "no_gain", "accepted")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read(path):
    with path.open(encoding="ascii", newline="") as stream:
        yield from csv.DictReader(stream)


def index(rows, keys=("case", "mode")):
    table = {}
    for row in rows:
        k = tuple(row[name] for name in keys)
        require(k not in table and None not in row and None not in row.values(), f"bad or repeat row {k}")
        table[k] = row
    return table


def load(directory=ROOT / "holdout", split="holdout", local=False):
    manifest = list(read(ROOT / "manifest.csv"))
    hashes = {}
    for row in manifest:
        key = row["sha256"]
        require(row["duplicate_of"] == hashes.get(key, ""), "invalid duplicate label")
        hashes.setdefault(key, row["case"])
    cases = {r["case"]: r for r in manifest if r["split"] == split and not r["duplicate_of"]}
    data = {"cases": cases}
    for name in ("runs", "pruning", "controls", "links"):
        data[name] = index(read(directory / f"{name}.csv"))
    for name in ("strict", "diagnostics"):
        data[name] = {i: r for (i,), r in index(read(directory / f"{name}.csv"), ("case",)).items()}
    files = {"local": "timings"} if local else {"msvc": "timings", "gcc": "timings_gcc"}
    data["platforms"] = tuple(files)
    for platform, name in files.items():
        data[platform] = index(read(directory / f"{name}.csv"))
    data["pairs"] = index(read(directory / "pairs.csv"), ("case", "step"))
    data["failures"] = list(read(directory / "failures.csv"))
    return data


def check_pairs(data):
    seen = Counter()
    for (i, step), row in data["pairs"].items():
        seen[i] += 1
        require(i in data["cases"] and int(step) < int(data["cases"][i]["tasks"]), "foreign prefix")
        def f(k):
            return float(row[k])
        def q(x, j):
            return max(f(x), f(j), f("other"))
        require(q("keep_x", "keep_j") == f("keep_q") and q("local_x", "local_j") == f("local_q"),
                f"joint prediction {i}")
        expected = {"joint": f("local_q") < f("keep_q"), "x_only": f("local_x") < f("keep_x"),
                    "j_only": f("local_j") < f("keep_j"),
                    "planned": f("local_q") < q("planned_x", "planned_j"),
                    "no_slots": q("free_local_x", "free_local_j") < q("free_x", "free_j")}
        require(all(int(row[k]) == value for k, value in expected.items()), f"prefix decision {i}")
        require(f("keep_s") == float(data["runs"][i, "full"]["makespan_s"]), f"wrong full replay {i}")
    for i in data["cases"]:
        require(seen[i] == int(data["controls"][i, "fixed"]["compared"]), f"prefix coverage {i}")


def verify(data):
    cases = data["cases"]
    require(cases and not data["failures"], "empty batch or verification failure")
    tables = {"runs": METHODS, "links": METHODS, "controls": (*RULES, "fixed"), "pruning": PRUNED}
    tables.update({platform: STATIC for platform in data["platforms"]})
    for name, modes in tables.items():
        require(data[name].keys() == {(i, m) for i in cases for m in modes}, f"unpaired {name}")
    require(cases.keys() == data["strict"].keys() == data["diagnostics"].keys(), "missing online records")
    check_pairs(data)
    for i, c in cases.items():
        n = int(c["tasks"])
        require(data["strict"][i]["processor_start_by_task"].count("|") == n, f"strict task count {i}")
        for m in METHODS:
            r = data["runs"][i, m]
            end = float(r["makespan_s"])
            require(isfinite(end) and end > 0 and 0 <= float(r["peak"]) <= 1, f"invalid replay {i}/{m}")
            busy = data["links"][i, m]["busy_seconds"]
            loads = [float(x.split("=")[1]) for x in busy.split("|") if x]
            require(isclose(sum(loads), float(r["service_s"])) and
                    isclose(float(r["utilization"]), sum(loads) / (int(c["links"]) * end)) and
                    isclose(float(r["peak"]), max(loads, default=0) / end), f"link totals {i}/{m}")
        for m in (*RULES, "fixed"):
            row = data["controls"][i, m]
            triggered, compared, projected = (int(row[k]) for k in ("triggered", "compared", "projections"))
            require(sum(int(row[k]) for k in REASONS) == n and 0 <= compared <= triggered <= n and
                    2 * compared <= projected <= 2 * triggered and row["moved"] == row["accepted"] and
                    compared == sum(int(row[k]) for k in ("tie", "no_gain", "accepted")), f"control counts {i}")
        full = data["runs"][i, "full"]
        for level, m in enumerate(PRUNED):
            r = data["runs"][i, m]
            a = data["pruning"][i, m]
            final = data["pruning"][i, "slot"]
            cuts = sum(int(a[k]) for k in PRUNED[1:])
            require(int(a["feasible"]) == int(full["trials"]) == int(a["trials"]) + cuts and
                    r["trials"] == a["trials"] and int(a["trials"]) >= n and
                    all(int(a[k]) == (int(final[k]) if j <= level else 0)
                        for j, k in enumerate(PRUNED[1:], 1)), f"cut accounting {i}/{m}")
            require(bool(a["min_loss_s"]) == bool(cuts) and (not cuts or float(a["min_loss_s"]) > 0),
                    f"cut margin {i}/{m}")
            require(all(v == full[k] for k, v in r.items() if k not in ("mode", "trials")) and
                    data["links"][i, m]["busy_seconds"] == data["links"][i, "full"]["busy_seconds"],
                    f"SP replay {i}/{m}")
    for platform in data["platforms"]:
        for key, t in data[platform].items():
            samples = [int(t[f"t{k}_ns"]) for k in range(1, 6)]
            require(min(samples) >= 0 and median(samples) == int(t["median_ns"]), f"bad median {key}")

def quartiles(values):
    if not values:
        return (None,) * 3
    if len(values) == 1:
        return (values[0],) * 3
    return quantiles(values, n=4, method="inclusive")


def pair_stats(rows):
    valid = [(i, a, b) for i, a, b in rows if a > 0 and b > 0]
    ratios = [a / b for _, a, b in valid]
    deltas = [a - b for _, a, b in valid]
    q1, med, q3 = quartiles(ratios)
    d1, dm, d3 = quartiles(deltas)
    worst = min(((a / b, i, a - b) for i, a, b in valid), default=(None, None, None))
    worst_delta = min(((a - b, i) for i, a, b in valid), default=(None, None))
    return dict(n=len(valid), missing=len(rows) - len(valid), better=sum(v > 0 for v in deltas),
                equal=deltas.count(0), worse=sum(v < 0 for v in deltas),
                base_median=median(a for _, a, _ in valid) if valid else None,
                mode_median=median(b for _, _, b in valid) if valid else None,
                q1=q1, median_ratio=med, q3=q3, worst_ratio=worst[0], worst_case=worst[1],
                delta_q1=d1, median_delta=dm, delta_q3=d3, worst_delta=worst_delta[0],
                worst_delta_case=worst_delta[1],
                median_gain=median((a - b) / a for _, a, b in valid) if valid else None)


def paired_timing(data, ids, platform, baseline, mode):
    def time(i, m):
        return int(data[platform][i, m]["median_ns"])

    stats = pair_stats([(i, time(i, baseline), time(i, mode)) for i in ids])
    trials = sum(int(data["runs"][i, mode]["trials"]) for i in ids)
    feasible = sum(int(data["runs"][i, "full"]["trials"]) for i in ids)
    cuts = {k: sum(int(data["pruning"][i, mode][k]) for i in ids)
            for k in ("lower", "capacity", "slot", "zero", "numeric")}
    return dict(platform=platform, baseline=baseline, mode=mode, **stats, feasible=feasible,
                trials=trials, reduction=1 - trials / feasible, **cuts)


def groups(cases):
    result = defaultdict(list)
    for i, c in cases.items():
        g = c["family"]
        result[g].append(i)
        if g in ("A", "B"):
            result["primary"].append(i)
            for key in ("shape", "topology", "processors", "target"):
                value = f"{float(c[key]):g}" if key == "target" else c[key]
                result[f"{g}.{key}.{value}"].append(i)
            if g == "B":
                result[f"B.rounds.{c['rounds']}"].append(i)
            result[f"{g}.{c['topology']}.p{c['processors']}"].append(i)
        result["config." + i.rsplit("_", 1)[0]].append(i)
    return result


def aggregate(data):
    out = defaultdict(list)
    pairs = defaultdict(list)
    for (i, _), r in data["pairs"].items():
        pairs[i].append(r)

    def makespan(i, mode):
        return float(data["runs"][i, mode]["makespan_s"])

    def sign(value):
        return "better" if value > 0 else "worse" if value < 0 else "equal"

    for group, ids in groups(data["cases"]).items():
        for m in METHODS:
            stats = pair_stats([(i, makespan(i, "heft"), makespan(i, m)) for i in ids])
            medians = {k: median(float(data["runs"][i, m][k]) for i in ids)
                       for k in ("compute_s", "service_s", "wait_s", "utilization", "peak")}
            out["quality"].append(dict(group=group, mode=m, **stats, **medians))
        for a, b in [("full", "joint"), ("x_only", "joint"), ("j_only", "joint"),
                     ("no_slots", "joint"), ("planned", "joint"), ("shared", "joint"),
                     ("full", "shared"), ("full", "x_only"), ("full", "j_only"),
                     ("heft", "no_queue"), ("no_queue", "full"), ("topo", "full")]:
            stats = pair_stats([(i, makespan(i, a), makespan(i, b)) for i in ids])
            out["contrasts"].append(dict(group=group, baseline=a, mode=b, **stats))
        for mode in (*RULES, "fixed"):
            rows = [data["controls"][i, mode] for i in ids]
            totals = {k: sum(int(row[k]) for row in rows) for k in
                      ("projections", "triggered", "compared", "moved", *REASONS)}
            out["triggers"].append(dict(group=group, mode=mode, n=len(rows),
                tasks=sum(int(data["cases"][i]["tasks"]) for i in ids),
                any_trigger=sum(int(r["triggered"]) > 0 for r in rows),
                any_move=sum(int(r["moved"]) > 0 for r in rows), **totals))
        matrix = Counter()
        disagreements = Counter()
        for i in ids:
            for row in pairs[i]:
                expected = sign(float(row["keep_q"]) - float(row["local_q"]))
                actual = sign(float(row["keep_s"]) - float(row["local_s"]))
                matrix[expected, actual] += 1
                for m in RULES[1:5]:
                    disagreements[m] += row["joint"] != row[m]
        diagnostics = [data["diagnostics"][i] for i in ids]
        out["prefixes"].append(dict(group=group, n=len(ids), comparable=sum(matrix.values()),
            reversed_cases=sum(int(row["reversed_links"]) > 0 for row in diagnostics),
            exposed_cases=sum(int(row["exposed_join_inputs"]) > 0 for row in diagnostics),
            chain_cases=sum(int(row["finish_chain_inputs"]) > 0 for row in diagnostics),
            independent_diff=sum(bool(row["first_joint_vs_x"]) for row in diagnostics),
            **{f"diff_{m}": disagreements[m] for m in RULES[1:5]},
            **{a+"_"+b: matrix[a, b] for a in ("better", "equal", "worse")
               for b in ("better", "equal", "worse")}))
        for platform in data["platforms"]:
            for m in STATIC:
                def duration(i, method):
                    return int(data[platform][i, method]["median_ns"])
                stats = pair_stats([(i, duration(i, "full"), duration(i, m)) for i in ids])
                out["overhead"].append(dict(group=group, platform=platform, mode=m, **stats))
            for j, m in enumerate(PRUNED):
                for ref in (("full", PRUNED[j-1]) if j else ("full",)):
                    out["timing"].append(dict(group=group, **paired_timing(data, ids, platform, ref, m)))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--split", choices=("dev", "holdout"), default="holdout")
    parser.add_argument("--input", type=Path, help="process a fresh local run with just timings.csv")
    parser.add_argument("--output", type=Path, help="new directory for full summary tables")
    parser.add_argument("--overview", action="store_true", help="save only primary, A, B and C groups")
    args = parser.parse_args()
    data = load(args.input or ROOT / args.split, args.split, local=args.input is not None)
    verify(data)
    tables = aggregate(data)
    if args.output:
        args.output.mkdir(parents=True, exist_ok=False)
        for name, rows in tables.items():
            with (args.output / f"{name}.csv").open("w", encoding="ascii", newline="") as file:
                writer = csv.DictWriter(file, fieldnames=list(rows[0]), lineterminator="\n")
                writer.writeheader()
                writer.writerows(r for r in rows if not args.overview or
                                 r["group"] in ("primary", "A", "B", "C"))
    print("verified", len(data["cases"]), "inputs", len(data["runs"]), "strategies x inputs")
    for row in tables["contrasts"]:
        if row["group"] in ("A", "B", "C", "primary") and row["baseline"] in ("x_only", "full") and row["mode"] == "joint":
            print(row["group"], row["baseline"], "vs joint", row["better"], row["equal"], row["worse"])
    for row in tables["timing"]:
        if row["group"] in ("A", "B", "C", "primary") and row["baseline"] == "full" and row["mode"] == "slot":
            print(row["group"], row["platform"], "full vs slot", row["feasible"], row["trials"],
                  row["median_ratio"], row["better"], row["equal"], row["worse"])


if __name__ == "__main__":
    main()
