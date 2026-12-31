"""Verify frozen Step 8.5 counters, opening decisions and timing summaries."""
import argparse
from collections import defaultdict
import csv
from pathlib import Path

from step82 import check_historical
from step6 import ROOT
from summarize_step82 import development, read, require
from summarize_step85 import POSITIONS as GATES, read_audit, retained, summarize
from verify_step82 import TRIALS, check_artifacts, record_rows
from verify_step84 import POSITIONS


def fixed_visits(trials):
    """Post-hoc reference only. Both 8.4 builds produced identical position tables."""
    path = ROOT / "examples/step84/msvc"
    check_artifacts(path)
    seen = defaultdict(dict)
    for r in read(path, "trials", TRIALS):
        i, m = r["case"], r["method"]
        if (i, m) in trials:
            key = int(r["task"]), int(r["processor"])
            require(key not in seen[i, m], "duplicate Step 8.4 trial")
            seen[i, m][key] = tuple(float(r[k]) for k in ("ready_s", "start_s", "eft_s"))
    for i, m in trials:
        if m in ("full", "ordered", "lower", "slot", "capacity", "tight", "fast"):
            require(trials[i, m] == seen[i, m], f"changed fixed trials {i}/{m}")

    ref = defaultdict(dict)
    for row in read(path, "positions", POSITIONS):
        if row["method"] != "tight" or row["checks"] != "LC":
            continue
        i = row["case"]
        key = int(row["task"]), int(row["processor"])
        require(key not in ref[i], "duplicate Step 8.4 opportunity")
        ref[i][key] = (int(row["prefix"]), int(row["visit"]), int(row["winner"]),
                       float(row["incumbent_s"]), float(row["lower_s"]), float(row["eft_s"]))
    return ref


def verify_switches(rows, model):
    """Recompute frozen decisions separately from the recorded cut counters."""
    last = {}
    states = defaultdict(lambda: 8506100)
    for row in rows:
        case, method = row["case"], row["method"]
        step = int(row["prefix"]), int(row["visit"])
        key = case, method
        require(key not in last or step > last[key], f"out-of-order decisions {key}")
        last[key] = step
        for stage in (1, 2):
            b = int(row[f"bin{stage}"])
            if b < 0:
                continue
            if method == "pressure":
                continue  # The C++ audit reconstructs the curve from the Full prefix.
            if method == "random":
                x = states[case]
                x ^= (x << 13) & 0xffffffff
                x ^= x >> 17
                x ^= (x << 5) & 0xffffffff
                states[case] = x
                expected = x & 1
            elif method in ("always", "never"):
                expected = int(method == "always")
            else:
                field = "predict" if method == "predict" else "benefit"
                expected = int(model[stage, b][field]) ^ int(method == "reverse")
            require(int(row[f"on{stage}"]) == expected, f"changed decision {key}/{step}/{stage}")


def validate(directory, sources=False):
    check_artifacts(directory, sources)
    cases = development()
    audit = read_audit(directory, cases)
    check_historical(audit, step83=True)
    trials = retained(directory, cases, audit)
    ref = fixed_visits(trials)
    with (ROOT / "examples/step85/model.csv").open(encoding="ascii", newline="") as f:
        model = {(int(r["stage"]), int(r["bin"])): r for r in csv.DictReader(f)}
    verify_switches(read(directory, "positions", GATES), model)
    tables = summarize(directory, cases=cases, audit=audit, trials=trials, reference=ref)
    summary = directory.parent / "summary" if directory.name == "data" else directory
    for key, rows in tables.items():
        if key == "cases" and directory.name != "data":
            continue  # Per-input ratios are rebuilt from raw timing rounds.
        with (summary / f"{key}.csv").open(encoding="ascii", newline="") as f:
            reader = csv.DictReader(f)
            require(reader.fieldnames == list(rows[0]) and list(reader) == record_rows(rows),
                    f"summary changed: {key}")
    print(directory.name, "case comparisons", len(tables["cases"]), "excluded",
          sum(r["status"] != "ok" for r in tables["cases"]), "fixed opportunities",
          sum(map(len, ref.values())))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--sources", action="store_true", help="also check the frozen sources")
    args = parser.parse_args()
    validate(args.directory, args.sources)
