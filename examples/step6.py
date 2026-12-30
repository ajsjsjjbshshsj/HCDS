"""Freeze the experiment inputs, enforce the split, then invoke the C++ experiment."""
import argparse
import csv
import hashlib
import io
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
REFERENCE = ROOT / "examples/step6"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def deduplicate(rows):
    names, seen, manifest = set(), {}, []
    for original in rows:
        row = original.copy()
        case = row["case"]
        payload = row.pop("payload")
        if not case or case in names or not payload or None in row:
            raise ValueError(f"invalid/repeated case {case}")
        names.add(case)
        key = digest(payload.encode("ascii"))
        row.update(sha256=key, duplicate_of=seen.get(key, ""))
        seen.setdefault(key, case)
        manifest.append(row)
    return manifest


def fingerprint(file):
    return digest(file.read_bytes().replace(b"\r\n", b"\n"))


def sources():
    paths = [*ROOT.glob("cpp/src/*.*"), *ROOT.glob("cpp/include/hcds/*.h"),
             ROOT / "CMakeLists.txt", ROOT / "docs/step6_protocol.md", ROOT / "examples/step6.py"]
    for name in ("verify_pruning", "test_support", "compare_schedules"):
        paths.append(ROOT / f"cpp/tests/{name}.h")
    paths.extend(ROOT.glob("examples/*.h"))
    paths.extend(ROOT.glob("examples/step6*.cpp"))
    return {p.relative_to(ROOT).as_posix(): fingerprint(p) for p in sorted(paths)}


def verify_files(root, expected):
    for name, sha in expected.items():
        if fingerprint(root / name) != sha:
            raise ValueError(f"frozen file changed: {name}")


def catalog(exe):
    text = subprocess.check_output([exe], encoding="ascii")
    rows = deduplicate(csv.DictReader(io.StringIO(text)))
    sizes = {s: sum(r["split"] == s for r in rows) for s in ("legacy", "dev", "holdout")}
    if sizes != {"legacy": 229, "dev": 176, "holdout": 880}:
        raise ValueError(f"unexpected split {sizes}")
    for split, seeds in [("dev", [6100, 6101]), ("holdout", range(10))]:
        for seed in seeds:
            batch = [r for r in rows if r["split"] == split and r["seed"] == str(seed)]
            if [sum(r["family"] == g for r in batch) for g in "ABC"] != [48, 32, 8]:
                raise ValueError(f"wrong configuration count at {seed}")
    return rows


def freeze(rows):
    REFERENCE.mkdir(parents=True, exist_ok=True)
    with (REFERENCE / "manifest.csv").open("x", newline="", encoding="ascii") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    record = sources()
    record["examples/step6/manifest.csv"] = fingerprint(REFERENCE / "manifest.csv")
    with (REFERENCE / "frozen.json").open("x", encoding="utf-8") as stream:
        json.dump(record, stream, sort_keys=True, indent=2)
        stream.write("\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="directory containing the two Release executables")
    parser.add_argument("action", choices=("freeze", "check", "dev", "holdout"))
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
    build = args.build.resolve()
    if args.action != "freeze":
        verify_files(ROOT, json.loads((REFERENCE / "frozen.json").read_text(encoding="utf-8")))
    rows = catalog(build / "step6_inputs")
    if args.action == "freeze":
        freeze(rows)
    with (REFERENCE / "manifest.csv").open(encoding="ascii") as stream:
        if rows != list(csv.DictReader(stream)):
            raise ValueError("input mismatch against frozen manifest")
    print("verified", len(rows), "inputs, duplicates",
          sum(bool(r["duplicate_of"]) for r in rows), flush=True)
    if args.action in ("check", "freeze"):
        return
    if args.output is None or args.output.exists():
        parser.error("a fresh output path is required")
    selected = [r["case"] for r in rows if r["split"] == args.action and not r["duplicate_of"]]
    cmd = [build / "step6_experiment", args.output, args.action]
    if args.verify_only:
        cmd.append("--verify-only")
    subprocess.run(cmd, input="\n".join(selected) + "\n", encoding="ascii", check=True)


if __name__ == "__main__":
    main()
