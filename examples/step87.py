"""Run a locked Step 8.7 experiment in a new directory, or verify its raw archive."""
import argparse
import gzip
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

import freeze87
from step6 import ROOT, fingerprint
from step82 import archive, environment
from summarize_step82 import require
from summarize_step87 import preflight, summarize
from independent87 import verify_intervals

RAW = {"clock1.csv", "clock2.csv", "design.csv", "audit.csv", "controls.csv", "inputs.csv",
       "positions.csv.gz", "positions_controls.csv.gz", "positions_slot.csv.gz",
       "dag.txt.gz", "replay.txt.gz", "timings1.csv.gz", "timings2.csv.gz", "rejected.csv"}


def checksum(path):
    return fingerprint(path) if path.suffix == ".csv" else hashlib.sha256(path.read_bytes()).hexdigest()


def artifact_check(directory, sources):
    lock = freeze87.verify(directory, sources)
    meta = json.loads((directory / "run.json").read_text(encoding="utf-8"))
    require(meta["sources"] == lock["sources"] and meta["lock"] == fingerprint(freeze87.LOCK)
            and re.fullmatch("[0-9a-f]{40}", meta["commit"]) and meta["warmup_pairs"] == 1
            and meta["rounds"] == 10 and set(meta["processes"]) == {"catalog","audit","1","2"}
            and set(meta["data"]) == RAW, "unverified run or configuration")
    for name, sha in meta["data"].items():
        require(checksum(directory / name) == sha, "changed archive "+name)


def verify(directory, sources=True, write=False):
    artifact_check(directory, sources)
    result = summarize(directory)
    dest = directory.parent / "summary" if directory.name == "data" else directory
    if write:
        dest.mkdir()
    for name, records in result.items():
        path = dest / (name + ".csv")
        if write:
            freeze87.save(path, records)
        expected = [{k: "" if v is None else str(v) for k,v in r.items()} for r in records]
        require(freeze87.rows(path) == expected, "summary mismatch "+name)
    verify_intervals(directory)
    print("verified",len(result["outcomes"]),"inputs,",len(result["cases"]),"pairs,",
          len(result["groups"]),"groups/contrasts, excluded",
          sum(r["status"] != "ok" for r in result["cases"]),flush=True)


def run(build, output, commit):
    # The lock must already exist in the named Git commit. A modified algorithm cannot reuse it.
    require(re.fullmatch("[0-9a-f]{40}", commit), "use a full freeze commit ID")
    saved = subprocess.check_output(["git","show",commit+":examples/step87/frozen.json"],cwd=ROOT)
    require(saved == freeze87.LOCK.read_bytes().replace(b"\r\n", b"\n"), "uncommitted lock")
    lock = freeze87.verify()
    exe = build / ("step87_experiment.exe" if os.name == "nt" else "step87_experiment")
    meta = environment(build,exe)
    meta.update(commit=commit,lock=fingerprint(freeze87.LOCK),sources=lock["sources"])
    output.mkdir(parents=True,exist_ok=False)
    raw, dest = output / "raw", output / "data"
    raw.mkdir()
    for mode in ("catalog","audit","1","2"):
        try:
            require(freeze87.verify()["sources"] == lock["sources"] and
                    checksum(exe) == meta["executable_sha256"], "changed binary or sources")
            with subprocess.Popen([exe,freeze87.PUBLIC,raw,mode],stderr=subprocess.PIPE) as p:
                meta["processes"][mode] = p.pid
                _, err = p.communicate()
                require(p.returncode == 0, err.decode("utf-8",errors="replace"))
            if mode == "catalog":
                freeze87.verify(raw)
            if mode == "audit":
                preflight(raw)
        except Exception as exc:
            (raw / "failure.txt").write_text(f"{mode} {exc}\n",encoding="utf-8")
            raise
        print(mode,"passed",flush=True)
    freeze87.verify(raw)
    archive(raw,dest,meta)
    for name in ("dag.txt","replay.txt"):
        path = dest / (name+".gz")
        path.write_bytes(gzip.compress((raw / name).read_bytes(),mtime=0))
        meta["data"][path.name] = checksum(path)
    (dest/"run.json").write_text(json.dumps(meta,indent=2,sort_keys=True)+"\n",encoding="utf-8",newline="\n")
    verify(dest,write=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    modes = ap.add_subparsers(dest="mode", required=True)
    check = modes.add_parser("verify")
    check.add_argument("directory",type=Path)
    check.add_argument("--sources",action="store_true")
    study = modes.add_parser("run")
    study.add_argument("build",type=Path)
    study.add_argument("output",type=Path)
    study.add_argument("commit")
    args = ap.parse_args()
    if args.mode == "run":
        run(args.build.resolve(),args.output.resolve(),args.commit)
    else:
        verify(args.directory,args.sources)
