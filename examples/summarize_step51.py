"""Check all Step 5.1 pairs and report full runs separately from prefix estimates."""
import csv
import sys
from collections import Counter
from pathlib import Path
from statistics import median, quantiles

RULES = ("full", "x_only", "j_only", "planned", "no_slots", "joint")


def load(directory):
    result = {}
    for name, columns in (("runs", ("strategy",)), ("timings", ("strategy",)),
                          ("pairs", ("step", "choice")), ("steps", ("step", "strategy"))):
        rows = {}
        with (directory / f"{name}.csv").open(encoding="utf-8", newline="") as f:
            for row in csv.DictReader(f):
                key = (row["case_id"], *(row[c] for c in columns))
                if key in rows or None in row or None in row.values():
                    raise ValueError(f"duplicate or incomplete {name} {key}")
                rows[key] = row
        result[name] = rows
    return result


def outcome(delta):
    return "better" if delta > 0 else "worse" if delta < 0 else "equal"


def validate(data):
    runs, steps, pairs = data["runs"], data["steps"], data["pairs"]
    ids = {i for i, _ in runs}
    expected = {(i, rule) for i in ids for rule in RULES}
    if not ids or set(runs) != expected or set(data["timings"]) != expected:
        raise ValueError("unpaired strategy or timing")
    for (i, rule), r in runs.items():
        t = data["timings"][i, rule]
        if median(int(t[f"ns{n}"]) for n in range(1, 6)) != int(t["median_ns"]):
            raise ValueError(f"bad median {i} {rule}")
        if r["full_s"] != runs[i, "full"]["replay_s"]:
            raise ValueError(f"wrong reference {i}")
        if rule != "full":
            for k in ("tasks", "feasible_trials", "projections", "compared"):
                if r[k] != runs[i, "joint"][k]:
                    raise ValueError(f"different budget {i} {k}")

    # No fitting. Reconstruct all five scores from the same two projections.
    matrix = Counter()
    seen = Counter()
    for i, step in {(i, k) for i, k, _ in pairs}:
        keep, move = (pairs[i, step, key] for key in ("keep", "local"))
        if keep["prefix"] != move["prefix"] or keep["replay_s"] != runs[i, "full"]["replay_s"]:
            raise ValueError(f"wrong prefix {i}")
        delta = float(keep["replay_s"]) - float(move["replay_s"])
        matrix[outcome(float(keep["q"]) - float(move["q"])), outcome(delta)] += 1
        for rule in RULES[1:]:
            d = steps[i, step, rule]
            for r, field in ((keep, "keep_score"), (move, "local_score")):
                key = {"planned": "plan", "no_slots": "free"}.get(rule, "corrected")
                x, j = float(r[key + "_x"]), float(r[key + "_j"])
                score = x if rule == "x_only" else j if rule == "j_only" else max(x, j, float(r["other"]))
                if score != float(d[field]) or (rule == "joint" and score != float(r["q"])):
                    raise ValueError(f"score mismatch {i} {rule}")
            adopt = float(d["local_score"]) < float(d["keep_score"])
            actual = runs[i, rule]
            if (d["selected_p"] != d["local_p" if adopt else "default_p"]
                    or int(actual["moved"]) != adopt or d["projections"] != "2"
                    or actual["replay_s"] != (move if adopt else keep)["replay_s"]):
                raise ValueError(f"decision or replay mismatch {i} {rule}")
        seen[i] += 1
    for i in ids:
        if seen[i] != int(runs[i, "joint"]["compared"]):
            raise ValueError(f"missing prefix {i}")
    return matrix


def summarize(data, reference, rule):
    runs = data["runs"]
    ids = [i for i, r in runs if r == rule]
    values = {i: float(runs[i, reference]["replay_s"]) - float(runs[i, rule]["replay_s"]) for i in ids}
    worst = min(values, key=values.get)
    counts = Counter(map(outcome, values.values()))
    q1, middle, q3 = quantiles(values.values(), method="inclusive")
    times = [int(data["timings"][i, rule]["median_ns"]) for i in ids]
    return dict(reference=reference, strategy=rule, cases=len(ids),
                better=counts["better"], equal=counts["equal"], worse=counts["worse"],
                q1_s=q1, median_delta_s=middle, q3_s=q3,
                worst_case=worst if values[worst] < 0 else "", worst_loss_s=max(0, -values[worst]),
                median_ns=median(times), **{key: sum(int(runs[i, rule][key]) for i in ids)
                for key in ("tasks", "feasible_trials", "projections", "compared", "moved")})


if __name__ == "__main__":
    records = load(Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent / "step51")
    confusion = validate(records)
    print("Prediction vs replay (rows and columns: better, equal, worse)", file=sys.stderr)
    for prediction in ("better", "equal", "worse"):
        print(*(confusion[prediction, actual] for actual in ("better", "equal", "worse")), file=sys.stderr)
    rows = [summarize(records, "full", r) for r in RULES]
    rows += [summarize(records, r, "joint") for r in RULES[1:-1]]
    writer = csv.DictWriter(sys.stdout, fieldnames=list(rows[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
