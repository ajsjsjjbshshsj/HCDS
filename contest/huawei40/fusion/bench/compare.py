"""Paired live benchmark. Each output must independently pass both verifiers."""
import argparse
import csv
import fcntl
from hashlib import sha256
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from native import CACHE, CONTEST, prepare
from workloads import dataset, encode


def run_one(folder, judge, solver, case):
    saved = folder/"saved.txt"
    cmd = [sys.executable, "-B", folder/"live.py", "--timeout", "15",
           "--measure", "--profile", "--save", saved, judge, folder/"case.in", solver]
    result = subprocess.run(cmd, text=True, capture_output=True, timeout=20, cwd=folder)
    if result.returncode or not result.stdout.startswith("VALID "):
        raise RuntimeError((result.returncode, result.stdout, result.stderr))
    report = dict(re.findall(r"(\w+)=([0-9.]+)", result.stdout))
    timing = dict(re.findall(r"(\w+)=([0-9.]+)", result.stderr))
    output = saved.read_text()
    saved.unlink()
    independent = case.check(output)
    for key, label in [("V","V"), ("D","sum_D"), ("C","max_C"), ("F","max_F")]:
        assert independent[key] == int(report[label])
    peaks = [int(s) for s in re.findall(r"peak_memory=(\d+)", result.stdout)]
    assert peaks == independent["peaks"]
    base = int(report.get("V_literal", 0))
    safe = int(report["V_safe"])
    work = sum(sum(ds) for _, ds, _ in case.jobs)
    end = case.jobs[-1][0]
    V = independent["V"]
    prefix = sum(int(t) for t in output.splitlines() if " " not in t) - int(
        next(t for t in reversed(output.splitlines()) if " " not in t))
    stages = {}
    if "prior" in timing and "trace" in timing:
        stages = dict(prior=timing["prior"], relax=timing.get("relax", timing["trace"]),
                      trace=timing["trace"])
    return dict(**stages, V=V, D=independent["D"], C=independent["C"], F=independent["F"],
                base=base or "", safe=safe, score=max(0, 2-V/base) if base else "",
                score_safe=max(0, 2-V/safe), cpu_s=timing["cpu_s"],
                user_s=timing["user_s"], system_s=timing["system_s"],
                wall_s=timing["wall_s"], rss_kib=timing["rss_kib"],
                cross=independent["cross"], peak_card=max(peaks),
                peaks=" ".join(map(str, peaks)), prefix=prefix,
                before_end=sum(t<=end for t in independent["ends"]),
                util=work/(case.b*len(case.caps)*independent["C"]),
                replies=sha256(output.encode()).hexdigest())


def measure(args, folder, exes):
    shutil.copyfile(CONTEST/"run.py", folder/"live.py")
    judge = exes["judge"][0]
    names = [n for n in exes if n != "judge"]
    selected = 0
    with args.output.open("x", newline="") as stream:
        writer = None
        for suite, group, tag, detail, case in dataset(folder, args.suite):
            if args.only and not re.search(args.only, tag):
                continue
            data = encode(case)
            (folder/"case.in").write_text(data)
            config = dict(suite=suite, group=group, tag=tag, seed_or_case=detail,
                          n=len(case.jobs), cards=len(case.caps), slots=case.b,
                          caps=" ".join(map(str, case.caps)),
                          last=case.jobs[-1][0], nodes=sum(len(d) for _, d, _ in case.jobs),
                          edges=sum(len(e) for _, _, e in case.jobs),
                          input_sha256=sha256(data.encode()).hexdigest())
            for trial in range(args.runs):
                rotate = (selected+trial) % len(names)
                for name in names[rotate:]+names[:rotate]:
                    exe, digest = exes[name]
                    try:
                        stats = run_one(folder, judge, exe, case)
                    except Exception as exc:
                        raise RuntimeError(f"invalid {tag} {name} trial={trial+1}") from exc
                    row = dict(**config, mode=name, trial=trial+1+(args.suite=="repeat"),
                               **stats, source_sha256=digest)
                    if writer is None:
                        writer = csv.DictWriter(stream, fieldnames=list(row), lineterminator="\n")
                        writer.writeheader()
                    writer.writerow(row)
                    stream.flush()
            selected += 1
            if selected % 10 == 0:
                print("passed", selected, tag, flush=True)
    assert selected, "no cases selected"
    print("passed", selected, "cases", selected*args.runs*len(names), "runs", flush=True)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--solution", type=Path, help="C++ source or submission ZIP")
    cli.add_argument("--mode", default="originals", help="label, or originals / opt / exp / v2")
    cli.add_argument("--suite", choices=["old", "holdout", "train", "all", "repeat"],
                     default="train")
    cli.add_argument("--runs", type=int, default=1)
    cli.add_argument("--output", type=Path, required=True, help="new CSV path")
    cli.add_argument("--only", help="regular expression on tag")
    cli.add_argument("--flags", default="", help="additional local compile flags")
    args = cli.parse_args()
    if not __debug__ or not sys.platform.startswith("linux"):
        cli.error("run with assertions enabled on Linux")
    if not args.runs > 0 or args.output.exists():
        cli.error("specify a positive run count and a new CSV path")
    original = args.mode in ("originals", "opt", "exp", "v2")
    if original == bool(args.solution) or args.mode == "judge":
        cli.error("choose an original or supply --solution and a distinct --mode")
    CACHE.mkdir(exist_ok=True, parents=True)
    with (CACHE/"timing.lock").open("a+b") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        exes = prepare(args.mode, args.solution, args.flags)
        with tempfile.TemporaryDirectory(prefix="h40bench-") as tmp:
            measure(args, Path(tmp), exes)


if __name__ == "__main__":
    main()
