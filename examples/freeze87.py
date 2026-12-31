"""Create or verify the Step 8.7 input and source lock without invoking a scheduler."""
import argparse
import csv
import gzip
import io
import json
import os
from pathlib import Path
import subprocess

from step6 import ROOT, digest, fingerprint, verify_files
from step86 import manifest
from summarize_step82 import require
import workflows87

BASE = ROOT / "examples/step87"
PUBLIC = BASE / "public"
LOCK = BASE / "frozen.json"


def rows(path):
    with path.open(newline="", encoding="ascii") as f:
        return list(csv.DictReader(f))


def save(path, records):
    with path.open("x", newline="", encoding="ascii") as f:
        w = csv.DictWriter(f, fieldnames=list(records[0]), lineterminator="\n")
        w.writeheader()
        w.writerows(records)


def graph_digest(n, edges):
    # Same numbered edge set convention as step86.manifest, independent of C++ formatting.
    lines = ["n " + float(n).hex()]
    lines.extend("edge " + float(u).hex() + " " + float(v).hex() for u, v in sorted(edges))
    return digest(("\n".join(lines) + "\n").encode("ascii"))


def history(build):
    exe = build / ("step6_inputs.exe" if os.name == "nt" else "step6_inputs")
    raw = subprocess.check_output([exe], encoding="ascii")
    old = rows(ROOT / "examples/step6/manifest.csv")
    historical = []
    for r, ref in zip(csv.DictReader(io.StringIO(raw)), old, strict=True):
        payload = r["payload"]
        require(r["case"] == ref["case"] and digest(payload.encode("ascii")) == ref["sha256"],
                "Step 6 historical generator drift")
        items = payload.split()
        p, _, links, n, m = map(int, items[:5])
        off = 5 + 3*p + 4*links + 2*n
        require(len(items) == off + 3*m, "invalid Step 6 payload")
        edges = [(int(items[j]), int(items[j+1])) for j in range(off, len(items), 3)]
        historical.append(dict(source="step6", case=r["case"], shape_sha256=graph_digest(n, edges)))
    historical.extend(dict(source="step86", case=r["case"], shape_sha256=r["shape_sha256"])
                      for r in rows(ROOT / "examples/step86/msvc/manifest.csv"))
    require(len(old) == 1285 and len(historical) == 1384, "incomplete historical inventory")
    return historical


def expected():
    matrix = {}
    for start, count, n in ((870100, 40, 100), (870200, 12, 50), (870300, 6, 500)):
        for j in range(count):
            group = f"s{start+j}"
            degree = 4 << (j % 4) if n < 500 else 16 << (j % 2)
            arrival = "spread" if j // (4 if n < 500 else 2) % 2 else "burst"
            for top in (("direct", "last", "middle") if n == 100 else ("direct", "middle")):
                matrix[f"{group}_{top}"] = (group, "small" if n == 50 else "join", start+j, n,
                                            degree, arrival, top, int(n == 100), 0)
    for r in rows(PUBLIC / "manifest.csv"):
        group = "public_" + r["id"]
        for top in ("direct", "last", "middle", "middle5"):
            matrix[group+"_"+top] = (group, "public", 0, int(r["tasks"]), int(r["max_indegree"]),
                                     "na", top.rstrip("5"), 0, 5 if top.endswith("5") else 0)
    return matrix


def isolation(records, forbidden):
    blocked = {r["shape_sha256"] for r in forbidden}
    shapes, bases, instances = {}, {}, set()
    for r in records:
        g, shape = r["group"], r["shape_sha256"]
        require(r["split"] == "holdout" and shape not in blocked, "development/holdout leakage")
        require(shapes.setdefault(shape, g) == g, "same numbered structure in multiple groups")
        require(bases.setdefault(g, r["dag_sha256"]) == r["dag_sha256"], "weighted DAG changed")
        require(r["input_sha256"] not in instances, "duplicate scenario")
        instances.add(r["input_sha256"])
    return len(bases)


def catalog(directory, forbidden):
    spec = expected()
    records = rows(directory / "design.csv")
    inputs = {r["case"]:r for r in records}
    require(len(inputs) == len(records) == 184 and inputs.keys() == spec.keys(), "wrong frozen cases")
    for name, r in inputs.items():
        require((r["group"], r["family"], int(r["seed"]), int(r["tasks"]), int(r["degree"]),
                 r["arrival"], r["topology"], int(r["primary"]), float(r["target"])) == spec[name]
                and r["speed"] == "mixed" and r["layout"] == "blocked" and r["processors"] == "8"
                and float(r["latency"]) == 0, "wrong design "+name)
    data = (directory / "dag.txt").read_bytes() if (directory / "dag.txt").exists() else \
        gzip.decompress((directory / "dag.txt.gz").read_bytes())
    hashes = manifest(data, inputs, public=PUBLIC, split="holdout")
    require(isolation(hashes, forbidden) == 65, "missing base graphs")
    return [{**inputs[r["case"]], **r} for r in hashes]


def source_paths():
    paths = [ROOT / "CMakeLists.txt", BASE / "history.csv", BASE / "manifest.csv"]
    for pattern in ("cpp/include/hcds/*.h", "cpp/src/*.*", "cpp/tests/*.h", "cpp/tests/test_step87*.cpp",
                    "examples/*.h", "examples/step87_experiment.cpp", "examples/step6_inputs.cpp",
                    "examples/step6/manifest.csv", "examples/step86/msvc/manifest.csv",
                    "examples/step86/public/manifest.csv", "examples/step85/model.csv",
                    "examples/step6.py", "examples/step82.py", "examples/step86.py",
                    "examples/summarize_step8[2456].py", "examples/workflows86.py",
                    "examples/*87.py", "examples/step87/public/**/*", "docs/step87_protocol.md",
                    "docs/step87_statistics.md", "docs/step87_sources.md", "docs/step87_replay.md"):
        paths.extend(ROOT.glob(pattern))
    return sorted(p for p in set(paths) if p.is_file())


def verify(directory=None, sources=True):
    lock = json.loads(LOCK.read_text(encoding="ascii"))
    if sources:
        verify_files(ROOT, lock["sources"])
    workflows87.verify()
    if directory is not None:
        actual = catalog(directory, rows(BASE / "history.csv"))
        require(actual == rows(BASE / "manifest.csv"), "frozen catalog mismatch")
    return lock


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("build", type=Path)
    ap.add_argument("catalog", type=Path)
    ap.add_argument("--freeze", action="store_true")
    args = ap.parse_args()
    workflows87.verify()
    old = history(args.build.resolve())
    records = catalog(args.catalog, old)
    if args.freeze:
        require(not LOCK.exists(), "already frozen")
        save(BASE / "history.csv", old)
        save(BASE / "manifest.csv", records)
        sources = {p.relative_to(ROOT).as_posix(): fingerprint(p) for p in source_paths()}
        with LOCK.open("x", encoding="ascii", newline="\n") as f:
            json.dump(dict(base="716c5ba941107c9886048c9263eecb3ca48670ca",
                           sources=sources), f, indent=2, sort_keys=True)
            f.write("\n")
    if LOCK.exists():
        require(old == rows(BASE / "history.csv"), "historical inputs changed")
        verify(args.catalog)
    print("checked 1384 historical rows, 65 new groups, 184 variants", "locked" if LOCK.exists() else "static")


if __name__ == "__main__":
    main()
