"""Validate one Step 8.2 development run and rebuild its paired timing tables."""
import argparse
import csv
import gzip
import json
from collections import Counter, defaultdict
from itertools import combinations, product
from math import isfinite
from pathlib import Path
from statistics import median, quantiles

from step6 import REFERENCE, ROOT, verify_files


METHODS = ("full", "ordered", "lower", "capacity", "slot")
OUTPUTS = ("light", "detail")
ROUTING = ("cold", "cache")
VARIANTS = tuple(product(METHODS, OUTPUTS, ROUTING))
PAIRS = (
    [(f"{a}.{o}.{r}", f"{b}.{o}.{r}") for o, r in product(OUTPUTS, ROUTING)
     for a, b in combinations(METHODS, 2)]
    + [(f"{m}.detail.{r}", f"{m}.light.{r}") for m, r in product(METHODS, ROUTING)]
    + [(f"{m}.{o}.cold", f"{m}.{o}.cache") for m, o in product(METHODS, OUTPUTS)]
)
AUDIT = ("case,method,output,routing,feasible,evaluated,records,lower,capacity,slot,"
         "zero,numeric,tasks,reservations,hops,makespan_s,status")
TIMING = "case,process,pair,round,order,a,b,a_ns,b_ns,a_trials,b_trials,status"
CLOCK = "process,seed,resolution_ns,clock_num,clock_den"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def development():
    # Only the input manifest is shared. Step 8 has its own binaries and protocol.
    frozen = json.loads((REFERENCE / "frozen.json").read_text(encoding="utf-8"))
    name = "examples/step6/manifest.csv"
    verify_files(ROOT, {name: frozen[name]})
    with (ROOT / name).open(encoding="ascii", newline="") as stream:
        cases = {r["case"]: r for r in csv.DictReader(stream)
                 if r["split"] == "dev" and not r["duplicate_of"]}
    require(Counter(r["family"] for r in cases.values()) == {"A": 96, "B": 64, "C": 16},
            "unexpected development split")
    return cases


def read(directory, name, header):
    paths = [directory / f"{name}.csv", directory / f"{name}.csv.gz"]
    found = [p for p in paths if p.is_file()]
    require(len(found) == 1, f"expected exactly one input for {name}")
    path = found[0]
    reader = gzip.open if path.suffix == ".gz" else open
    with reader(path, "rt", newline="", encoding="ascii") as stream:
        rows = csv.DictReader(stream)
        require(rows.fieldnames == header.split(","), f"bad header in {name}")
        for r in rows:
            require(None not in r and None not in r.values(), f"invalid {name} row {rows.line_num}")
            yield r


def read_audit(directory, cases):
    audit = {}
    for r in read(directory, "audit", AUDIT):
        i = r["case"]
        variant = r["method"], r["output"], r["routing"]
        key = i, ".".join(variant)
        require(i in cases and variant in VARIANTS and key not in audit and r["status"] == "ok",
                f"foreign, duplicate or failed audit {key}")
        v = {k: int(r[k]) for k in AUDIT.split(",")[4:-2]}
        n, p = int(cases[i]["tasks"]), int(cases[i]["processors"])
        end = float(r["makespan_s"])
        require(min(v.values()) >= 0 and v["tasks"] == n and isfinite(end) and end > 0 and
                n <= v["evaluated"] <= v["feasible"] <= n * p and
                v["numeric"] + v["zero"] <= v["evaluated"] and
                v["records"] == (v["evaluated"] if r["output"] == "detail" else 0) and
                v["evaluated"] + sum(v[k] for k in METHODS[2:]) == v["feasible"],
                f"audit accounting {key}")
        audit[key] = dict(v, makespan_s=end)
    require(len(audit) == len(cases) * len(VARIANTS), "missing audit variants")
    for i in cases:
        base = audit[i, "slot.light.cold"]
        for j, m in enumerate(METHODS):
            ref = audit[i, f"{m}.light.cold"]
            for o, route in product(OUTPUTS, ROUTING):
                v = audit[i, f"{m}.{o}.{route}"]
                require(all(v[k] == base[k] for k in
                            ("feasible", "makespan_s", "reservations", "hops")) and
                        all(v[k] == ref[k] for k in v if k != "records") and
                        all(v[k] == (base[k] if level <= j else 0)
                            for level, k in enumerate(METHODS[2:], 2)),
                        f"replay or pruning mismatch {i}/{m}/{o}/{route}")
    return audit


def read_process(directory, process, cases, audit, *, pairs=PAIRS, seed_base=8206100):
    # Pair numbers are shuffled separately for each input and process.
    # The endpoints identify a comparison across processes.
    clocks = list(read(directory, f"clock{process}", CLOCK))
    require(len(clocks) == 1, f"missing or duplicate clock for process {process}")
    clock = clocks[0]
    resolution = int(clock["resolution_ns"])
    require(clock["process"] == str(process) and int(clock["seed"]) == seed_base + process
            and min(resolution, int(clock["clock_num"]), int(clock["clock_den"])) > 0,
            f"invalid clock or seed for process {process}")
    data = defaultdict(dict)
    labels = {}
    for r in read(directory, f"timings{process}", TIMING):
        i, a, b = r["case"], r["a"], r["b"]
        key = i, a, b
        pair, turn = int(r["pair"]), int(r["round"])
        require(r["process"] == str(process) and i in cases and (a, b) in pairs and
                1 <= pair <= len(pairs) and 1 <= turn <= 10 and turn not in data[key] and
                labels.setdefault((i, pair), key) == key,
                f"invalid or duplicate timing {key} process {process} pair {pair} round {turn}")
        require(int(r["a_trials"]) == audit[i, a]["records"] and
                int(r["b_trials"]) == audit[i, b]["records"], f"wrong output count {key}")
        x, y = int(r["a_ns"]), int(r["b_ns"])
        valid = min(x, y) >= resolution
        require(0 <= min(x, y) and max(x, y) < 2**63 and
                r["status"] == ("ok" if valid else "below_resolution"),
                f"failed or invalid measurement {key}")
        data[key][turn] = (r["order"], x, y, valid)
    require(len(data) == len(cases) * len(pairs), f"missing comparisons in process {process}")
    for key, sample in data.items():
        require(Counter(t[0] for t in sample.values()) == {"AB": 5, "BA": 5},
                f"missing or unbalanced rounds in process {process} for {key}")
    return data


def per_case(key, first, second, audit):
    i, a, b = key
    sample = [*first.values(), *second.values()]
    missing = sum(not valid for _, _, _, valid in sample)
    row = dict(case=i, a=a, b=b, a_records=audit[i, a]["records"], b_records=audit[i, b]["records"],
               below_resolution=missing, status="below_resolution" if missing else "ok")
    # A censored observation excludes this entire input/contrast, preserving balance.
    if missing:
        return dict(row, ratio=None, delta_ns=None, ab=None, ba=None, order_delta=None,
                    p1=None, p2=None, process_delta=None)

    def ratio(rows):
        return median(x / y for _, x, y, _ in rows)

    ab, ba = (ratio(t for t in sample if t[0] == order) for order in ("AB", "BA"))
    p1, p2 = ratio(first.values()), ratio(second.values())
    return dict(row, ratio=ratio(sample), delta_ns=median(x - y for _, x, y, _ in sample),
                ab=ab, ba=ba, order_delta=ab - ba, p1=p1, p2=p2, process_delta=p1 - p2)


def strata(cases, audit):
    groups = defaultdict(list)
    for i, info in cases.items():
        groups[info["family"]].append(i)
        if info["family"] == "C":
            continue
        groups["primary"].append(i)
        for k in ("shape", "topology", "processors"):
            groups[f"{k}={info[k]}"].append(i)
        cuts = audit[i, "slot.light.cold"]
        groups["extra" if cuts["capacity"] + cuts["slot"] else "no_extra"].append(i)
    return groups


def per_group(group, a, b, rows):
    valid = [r for r in rows if r["status"] == "ok"]
    ratios = [r["ratio"] for r in valid]
    worst = min(valid, key=lambda r: r["ratio"], default=None)
    result = dict(group=group, a=a, b=b, n=len(valid), missing=len(rows) - len(valid),
                  below_resolution=sum(r["below_resolution"] for r in rows),
                  better=sum(x > 1 for x in ratios), equal=ratios.count(1),
                  worse=sum(x < 1 for x in ratios))
    for k in ("ratio", "ab", "ba"):
        values = [r[k] for r in valid]
        q = quantiles(values, n=4, method="inclusive") if len(values) > 1 else (values or [None]) * 3
        result[f"{k}_q1"], result[f"median_{k}"], result[f"{k}_q3"] = q
    for k in ("delta_ns", "order_delta", "p1", "p2", "process_delta"):
        result[f"median_{k}"] = median(r[k] for r in valid) if valid else None
    result["order_flip"] = sum((r["ab"] - 1) * (r["ba"] - 1) < 0 for r in valid)
    result["process_flip"] = sum((r["p1"] - 1) * (r["p2"] - 1) < 0 for r in valid)
    return dict(result, worst_case=worst and worst["case"], worst_ratio=worst and worst["ratio"],
                worst_delta_ns=worst and worst["delta_ns"])


def selection(groups):
    candidates = {r["b"]: r for r in groups if r["group"] == "primary" and r["a"] == "full.light.cold"}
    scores = []
    for m in METHODS[1:]:
        r = candidates[f"{m}.light.cold"]
        scores.append(dict(method=m, n=r["n"], missing=r["missing"], median_ratio=r["median_ratio"]))
    # max keeps the first method on ties, favouring fewer screening levels.
    best = None if any(r["missing"] for r in scores) else max(scores, key=lambda r: r["median_ratio"])
    return [dict(r, selected=int(r is best)) for r in scores]


def summarize(directory):
    cases = development()
    audit = read_audit(directory, cases)
    first, second = (read_process(directory, p, cases, audit) for p in (1, 2))
    details = {}
    for i in cases:
        for a, b in PAIRS:
            key = i, a, b
            details[key] = per_case(key, first[key], second[key], audit)
    groups = [per_group(group, a, b, [details[i, a, b] for i in ids])
              for group, ids in strata(cases, audit).items() for a, b in PAIRS]
    return {"cases": list(details.values()), "groups": groups, "winner": selection(groups)}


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
    for row in result["winner"]:
        print(row["method"], row["median_ratio"], "selected" if row["selected"] else "")
    print("input comparisons", len(result["cases"]), "excluded",
          sum(r["status"] != "ok" for r in result["cases"]))


if __name__ == "__main__":
    main()
