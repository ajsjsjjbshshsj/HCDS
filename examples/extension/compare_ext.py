"""Compare frozen runs across architectures and explain which opportunities the gate omits."""
from collections import Counter
from hashlib import sha256
import argparse
import gzip
import json
import math
from pathlib import Path

from bench import HOSTS, HERE, artifact_hashes, check_freeze, digest, encode, LOCK, raw, records, require

ROOT = HERE / "results"
FREEZE = "c6a906e7096c5f10b29b2f916fae3f6fb0c52319"
NAMES = ("dag.txt", "positions.csv", "replay.txt")


def uncompressed_digest(path):
    result = sha256()
    with gzip.open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(262144), b""):
            result.update(chunk)
    return result.hexdigest()


def work_identity(folder):
    # Allocator capacity is implementation-specific. Actual clock samples and hardware
    # metadata are intentionally not expected to match another machine.
    return [{k: v for k, v in r.items() if k != "peak_bytes"}
            for r in records(folder/"work.csv")]


def compare_work(reference, rows):
    require(len(reference) == len(rows), "incomplete work counts")
    differences = []
    for a,b in zip(reference, rows):
        delta = {key for key in a if a[key] != b[key]}
        if not delta:
            continue
        require(a["method"] == "compact" and delta == {"windows", "queries"}
                and int(a["windows"])-int(b["windows"]) == int(a["queries"])-int(b["queries"]),
                "unexpected cross-build difference in "+a["case"])
        differences.append(dict(case=a["case"], method=a["method"],
                                msvc_windows=a["windows"], gcc_windows=b["windows"],
                                msvc_queries=a["queries"], gcc_queries=b["queries"]))
    return differences


def check_hosts(root):
    baseline = gcc_counts = None
    for tag in HOSTS:
        path = root/tag
        run = json.loads((path/"run.json").read_bytes())
        require(run["host"] == tag and run["commit"] == FREEZE and run["lock"] == digest(LOCK)
                and artifact_hashes(path) == run["files"], "unverified run "+tag)
        if tag == "arm":
            require(run["architecture"] == "aarch64" and run["run_id"], "missing independent runner")
        actual = {key:uncompressed_digest(path/(key+".gz")) for key in NAMES}
        counts = work_identity(path)
        if tag == "msvc":
            reference = counts
        elif gcc_counts is None:
            gcc_counts = counts
        else:
            require(counts == gcc_counts, "GCC work counts differ between hosts")
        if not baseline:
            baseline = actual
        else:
            for key in baseline:
                require(baseline[key] == actual[key], "architecture mismatch: "+tag+" "+key)
    return baseline, compare_work(reference, gcc_counts)


def opportunity_bin(row):
    # The lower bound and direct envelope are never disabled. Classify the
    # incremental Fast witnesses, whose remote inputs and incumbent exist.
    if row["sub"] == "0":
        return None
    require(row["tight"] == "0" and row["fast"] == row["compact"] == "1",
            "invalid marginal position")
    low, high, duration = (float(row[s]) for s in ("l", "u", "duration"))
    require(math.isfinite(high) and 0 <= low <= high and duration > 0, "invalid slack")
    few = int(row["remote"]) < 8
    loose = high-low > duration
    require(int(row["gate"]) == int(row["used"]) == int(not (few or loose)), "wrong routing")
    if few and loose:
        return "both"
    if few:
        return "few_only"
    return "loose_only" if loose else "kept"


def diagnostics(path, manifest):
    rows = {r["case"]:r for r in manifest}
    count = {k:Counter() for k in ("all","join","join_p8","join_p16","join_p32",
                                  "small","large","cycles","pypsa")}
    for r in records(path):
        info = rows[r["case"]]
        names = ["all", info["family"]]
        if info["family"] == "join":
            names.append("join_p"+info["processors"])
        label = opportunity_bin(r)
        for key in names:
            c = count[key]
            c["feasible"] += 1
            c["ties"] += bool(r["u"]) and float(r["eft"]) == float(r["u"])
            c["prepared"] += int(r["gate"])
            # Includes conservative numeric fallback. This count is an upper
            # bound on entries to the second stage, not completed bucket scans.
            c["possible"] += r["gate"] == "1" and r["tight"] == "0"
            if label:
                c["added"] += 1
                c[label] += 1
    fields = "feasible ties prepared possible added kept few_only loose_only both".split()
    return [dict(group=k, **{f:r[f] for f in fields}) for k,r in count.items()]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    manifest = check_freeze()
    identity, differences = check_hosts(ROOT)
    print("identical uncompressed artifacts", identity)
    print("MSVC vs GCC scan-count differences",len(differences))
    rows = diagnostics(ROOT/"msvc/positions.csv.gz",manifest)
    for name, data in [("opportunities.csv",rows), ("scanner_differences.csv",differences)]:
        out = ROOT/name
        if args.check:
            require(encode(data) == raw(out), "reconstruction mismatch: "+name)
        else:
            out.write_bytes(encode(data))
    print(rows[0])
