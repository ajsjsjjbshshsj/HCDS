"""Paired Linux measurements. Launch a fresh solver and the unchanged judge per row."""

import argparse
import csv
from pathlib import Path
import subprocess
import sys
import tempfile

import stress

ROOT = Path(__file__).resolve().parents[1]
MODES = {
    "p0": ["hw40_submission"],
    "io": ["hw40_io_control"],
    "work": ["hw40_p1", "--work-only"],
    "p1-1": ["hw40_p1_submission"],
}


def measure(build, case, command, same_cpu):
    binary, *options = command
    cmd = [sys.executable, ROOT / "run.py", "--measure"]
    if same_cpu:
        cmd.append("--single-cpu")
    cmd.extend([build / "hw40_judge", case, build / binary, *options])
    run = subprocess.run(cmd, capture_output=True, text=True, timeout=40)
    if run.returncode or not run.stdout.startswith("VALID "):
        raise RuntimeError(f"{case.stem} {command} failed: {run.stdout} {run.stderr}")
    fields = dict(item.split("=", 1) for item in
                  (run.stderr + run.stdout.splitlines()[0]).split() if "=" in item)
    fields["within_1s"] = int(float(fields["cpu_s"]) <= 1)
    return fields


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--focus", nargs="+", help="select case names without .in")
    parser.add_argument("--previous", type=Path,
                        help="compare only the previous P1 executable and the current ZIP build")
    args = parser.parse_args()
    if args.repeats <= 0 or not sys.platform.startswith("linux"):
        parser.error("use a positive repeat count and Linux (wait4 CPU accounting)")
    with tempfile.TemporaryDirectory() as temp, args.csv.open("x", newline="") as out:
        folder = Path(temp)
        stress.main(folder)
        (folder / "gap.in").write_text("1 1 1\n1\n50000 1\n1 2 1\n1 1\n1 2 1\n")
        cases = sorted([*folder.glob("*.in"), *(ROOT / "examples").glob("*.in")])
        if args.focus:
            cases = [c for c in cases if c.stem in args.focus]
            if {c.stem for c in cases} != set(args.focus):
                parser.error("unknown case name")
        writer = csv.DictWriter(out, lineterminator="\n", fieldnames=[
            "case", "affinity", "repeat", "mode", "user_s", "system_s", "cpu_s",
            "rss_kib", "within_1s", "sum_D", "max_C", "max_F", "V"
        ])
        writer.writeheader()
        for case in cases:
            long_gap = case.stem in {"idle", "late", "gap"}
            # Single-card idle cases do not depend on the capacity tie breaker.
            commands = MODES
            if args.previous:
                commands = {"p1": [args.previous.resolve()], "p1-1": MODES["p1-1"]}
            modes = [m for m in commands if m != "work" or not long_gap]
            costs = {}
            for same_cpu in ([False, True] if long_gap else [False]):
                for i in range(args.repeats):
                    offset = i % len(modes)
                    for mode in modes[offset:] + modes[:offset]:
                        stats = measure(args.build, case, commands[mode], same_cpu)
                        writer.writerow(dict(case=case.stem, repeat=i, mode=mode, **stats))
                        out.flush()
                        value = stats["V"]
                        if costs.setdefault(mode, value) != value:
                            raise RuntimeError(f"{case.stem}: non-reproducible {mode}")
                    left, right = ("p1", "p1-1") if args.previous else ("p0", "io")
                    if costs[left] != costs[right]:
                        raise RuntimeError(f"{case.stem}: I/O changed {left} cost")
            print(case.stem, costs, flush=True)


if __name__ == "__main__":
    main()
