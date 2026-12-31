"""Run a fresh Step 8.6 paired development study with checked input identities."""
import argparse
import csv
import gzip
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

from step6 import ROOT, fingerprint
from step82 import archive, environment
from summarize_step82 import require
from summarize_step86 import preflight
from verify_step86 import check_matrix

PUBLIC = ROOT / "examples/step86/public"


def manifest(data, inputs, *, public=PUBLIC, split="development"):
    records = data.decode("ascii").splitlines()
    chunks = {}
    for line in records:
        if line.startswith("case "):
            key = line[5:]
            require(key in inputs and key not in chunks, "unknown or duplicate graph")
            chunks[key] = []
        else:
            require(chunks and line, "unframed input")
            chunks[key].append(line.split())
    require(chunks.keys() == inputs.keys(), "missing graph")
    seen, source, shapes, budgets = {}, {}, {}, {}
    result = []
    for key, lines in chunks.items():
        info = inputs[key]
        tasks = [r[1:] for r in lines if r[0] == "task"]
        edges = [r[1:] for r in lines if r[0] == "edge"]
        ps = [r for r in lines if r[0] == "processor"]
        require(len(tasks) == int(info["tasks"]) and len(edges) == int(info["edges"])
                and len(ps) == int(info["processors"]), "mismatched graph counts")
        job_data = [(float(work), float(mem)) for i, work, mem in tasks]
        arc_data = [(int(u), int(v), float(b)) for u, v, b in edges]
        work = sum(w for w, _ in job_data)
        size = sum(b for _, _, b in arc_data)
        require(work == float(info["work_mi"]) and size == float(info["bytes"]), "wrong graph budget")
        if info["primary"] == "1":
            require(budgets.setdefault(info["seed"], (work, size)) == (work, size),
                    "different total work or traffic in matched primary cases")
        if info["family"] == "public":
            name = info["group"].removeprefix("public_")
            require(name in (public / "index.txt").read_text(encoding="ascii").splitlines(), "foreign source")
            rows = (public / f"{name}.txt").read_text(encoding="ascii").splitlines()
            n, m = map(int, rows[0].split())
            require(n == len(job_data) and m == len(arc_data) and len(rows) == 1+n+m and
                    job_data == [tuple(map(float,r.split())) for r in rows[1:n+1]] and
                    sorted(arc_data) == sorted(tuple(map(float,r.split())) for r in rows[n+1:]),
                    "public conversion changed after loading")

        def digest(rows):
            # Canonical numeric representation across C++ standard libraries.
            def tok(x):
                try:
                    return float(x).hex()
                except ValueError:
                    return x
            payload = "".join(" ".join(map(tok, line)) + "\n" for line in rows)
            return hashlib.sha256(payload.encode("ascii")).hexdigest()

        instance = digest(lines)
        dag = digest([r for r in lines if r[0] in ("task", "edge")])
        shape = digest([["n",len(tasks)]] + [["edge",u,v] for u,v,_ in sorted(arc_data)])
        require(instance not in seen, f"duplicate scenario {seen.get(instance)} {key}")
        seen[instance] = key
        require(source.setdefault((info["group"], info["arrival"]), dag) == dag,
                "changed DAG in a network or scale comparison")
        require(shapes.setdefault(info["group"], shape) == shape, "changed structure within group")
        result.append(dict(case=key, group=info["group"], split=split,
                           shape_sha256=shape, dag_sha256=dag, input_sha256=instance))
    return result


def verify_manifest(directory, write=False):
    with (directory / "inputs.csv").open(encoding="ascii", newline="") as stream:
        inputs = {r["case"]:r for r in csv.DictReader(stream)}
    data = ((directory / "dag.txt").read_bytes() if write else
            gzip.decompress((directory / "dag.txt.gz").read_bytes()))
    rows = manifest(data, inputs)
    file = directory / "manifest.csv"
    if write:
        with file.open("x", encoding="ascii", newline="") as out:
            writer = csv.DictWriter(out, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
    else:
        with file.open(encoding="ascii", newline="") as stream:
            require(list(csv.DictReader(stream)) == rows, "changed input manifest")
    return rows


def metadata(build, exe):
    meta = environment(build, exe)
    paths = [ROOT / "examples" / f for f in (
        "step85/model.csv", "step86_experiment.cpp", "step86.py", "workflows86.py",
        "summarize_step82.py", "summarize_step84.py", "summarize_step85.py",
        "summarize_step86.py", "verify_step86.py")]
    paths += [ROOT / "docs/step86_protocol.md", *ROOT.glob("cpp/tests/test_step86*.cpp"),
              *PUBLIC.glob("*.txt"), PUBLIC / "manifest.csv"]
    for path in paths:
        meta["sources"][path.relative_to(ROOT).as_posix()] = fingerprint(path)
    return meta


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--match", type=Path, help="compare input identities with another build")
    args = parser.parse_args()
    build = args.build.resolve()
    exe = build / ("step86_experiment.exe" if os.name == "nt" else "step86_experiment")
    meta = metadata(build, exe)
    args.output.mkdir(parents=True, exist_ok=False)
    raw = args.output / "raw"
    raw.mkdir()
    subprocess.run([sys.executable, "-B", ROOT / "examples/workflows86.py"], check=True)
    for action in ("audit", "1", "2"):
        before = metadata(build, exe)
        require(all(meta[k] == before[k] for k in ("sources","executable_sha256")), "changed inputs or binary")
        with subprocess.Popen([exe, PUBLIC, raw, action], stderr=subprocess.PIPE, encoding="utf-8",
                              errors="replace") as child:
            meta["processes"][action] = child.pid
            _, err = child.communicate()
            if child.returncode:
                (raw / "failure.txt").write_text(err, encoding="utf-8")
                raise RuntimeError(f"{action} failed: {err}")
        if action == "audit":
            matrix, _, _ = preflight(raw)
            check_matrix(matrix)
            verify_manifest(raw, write=True)
            if args.match:
                require(fingerprint(raw / "manifest.csv") == fingerprint(args.match / "manifest.csv"),
                        "different input identities across builds")
            print("all inputs and position records checked", flush=True)
    require(metadata(build, exe)["sources"] == meta["sources"], "source changed during timing")
    dest = args.output / "data"
    archive(raw, dest, meta)
    graph = dest / "dag.txt.gz"
    graph.write_bytes(gzip.compress((raw / "dag.txt").read_bytes(), mtime=0))
    meta["data"][graph.name] = hashlib.sha256(graph.read_bytes()).hexdigest()
    (dest / "run.json").write_text(json.dumps(meta, sort_keys=True, indent=2)+"\n",
                                  encoding="utf-8", newline="\n")
    subprocess.run([sys.executable, "-B", ROOT / "examples/summarize_step86.py",
                    dest, args.output / "summary"], check=True)


if __name__ == "__main__":
    main()
