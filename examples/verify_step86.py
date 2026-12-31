"""Read-only Step 8.6 archive verification, including raw inputs and paired statistics."""
import argparse
from collections import Counter
import csv
from hashlib import sha256
from itertools import product
import json
from pathlib import Path

from step6 import ROOT, fingerprint, verify_files
from summarize_step82 import require
from summarize_step86 import read_inputs, summarize
from verify_step82 import record_rows


FILES = {"inputs.csv", "audit.csv", "rejected.csv", "manifest.csv", "clock1.csv", "clock2.csv",
         "positions.csv.gz", "timings1.csv.gz", "timings2.csv.gz", "dag.txt.gz"}


def check_artifacts(directory, sources):
    meta = json.loads((directory / "run.json").read_text(encoding="utf-8"))
    require(set(meta["processes"]) == {"audit", "1", "2"}, "missing phase")
    require(meta["warmup_pairs"] == 1 and meta["rounds"] == 10, "unexpected timing protocol")
    require(set(meta["data"]) == FILES, "unexpected Step 8.6 archive contents")
    if sources:
        verify_files(ROOT, meta["sources"])
    for name, expected in meta["data"].items():
        path = directory / name
        value = fingerprint(path) if name.endswith(".csv") else sha256(path.read_bytes()).hexdigest()
        require(value == expected, f"archive changed: {name}")


def check_matrix(cases):
    primary = [r for r in cases.values() if r["primary"] == "1"]
    expected = product(("86001", "86002"), ("2", "4", "8", "16", "32"),
                       ("burst", "spread"), ("direct", "last", "middle"))
    actual = Counter((r["seed"], r["degree"], r["arrival"], r["topology"]) for r in primary)
    require(actual == Counter(expected), "incomplete or duplicated primary matrix")
    for r in primary:
        require(r["group"] == f'join_100_k{r["degree"]}_s{r["seed"]}' and r["speed"] == "mixed"
                and r["layout"] == "blocked" and float(r["target"]) == float(r["latency"]) == 0,
                "changed primary base or controls")
    require({int(r["processors"]) for r in cases.values()} >= {4, 8, 16, 32, 64}
            and {int(r["tasks"]) for r in cases.values()} >= {50, 100, 250, 500, 1000}
            and any(r["tasks"] == "1000" and r["processors"] == "64" for r in cases.values()),
            "missing scale check")
    public = [r for r in cases.values() if r["family"] == "public"]
    bases = ("public_montage_dss05", "public_montage_2mass005", "public_seismology_100p", "public_seismology_200p")
    modes = (("direct", 0), ("last", 0), ("middle", 0), ("middle", 5))
    observed = Counter((r["group"], (r["topology"], float(r["target"]))) for r in public)
    require(observed == Counter(product(bases, modes)) and all(r["processors"] == "8" for r in public),
            "missing public source or unmatched sensitivity input")
    require(len(cases) == 99 and {"small", "chain"} <= {r["family"] for r in cases.values()},
            "incomplete Step 8.6 development matrix")


def validate(directory, sources=False):
    from step86 import verify_manifest

    check_artifacts(directory, sources)
    verify_manifest(directory)
    check_matrix(read_inputs(directory))
    rebuilt = summarize(directory)
    summary = directory.parent / "summary" if directory.name == "data" else directory
    for name, rows in rebuilt.items():
        with (summary / f"{name}.csv").open(encoding="ascii", newline="") as stream:
            records = csv.DictReader(stream)
            require(records.fieldnames == list(rows[0]) and list(records) == record_rows(rows),
                    f"changed summary: {name}")
    print(directory.name, "case comparisons", len(rebuilt["cases"]), "excluded",
          sum(r["status"] != "ok" for r in rebuilt["cases"]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--sources", action="store_true", help="verify current sources against run.json")
    args = parser.parse_args()
    validate(args.directory, args.sources)
