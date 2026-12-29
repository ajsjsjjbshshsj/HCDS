"""Compare the wire, P3 and P4.0 binaries through the same live judge on Linux."""

import argparse
import csv
from hashlib import sha256
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from compare import ROOT
from measure_p2 import suite, inputs
from measure_p3 import holdout, limits


def blocked(jobs, nodes, online, extra=0):
    # Only one of 64 GPUs fits even a single 100-unit tensor. Idle slots
    # force repeated failed placement attempts until the soft budget expires.
    lines = [f"{jobs} 64 1", "1500" + " 1" * 63]
    if not online:
        lines.append(f"0 {jobs}")
    for i in range(jobs):
        n = nodes + (extra if i == 0 else 0)
        if online:
            lines.append(f"{i} 1")
        lines += [f"{i+1} {n} {n-1}", " ".join(str(1 + (31*i+j) % 100) for j in range(n))]
        lines.extend(f"{j} {j+1} 100" for j in range(1, n))
    return "\n".join(lines) + "\n"


def cases(group):
    if group == "regression":
        yield from suite()
        yield from holdout()
        yield from limits()
    elif group == "budget":
        yield "blocked_batch", blocked(2000, 16, False)
        yield "blocked_online", blocked(2000, 16, True)
        yield "threshold_3000", blocked(200, 15, True)
        yield "threshold_3001", blocked(200, 15, True, 1)
    else:
        yield from inputs(["gap", "idle"]).items()


def measure(build, mode, case, output, single):
    cmd = [sys.executable, "-B", ROOT/"run.py", "--measure", "--profile", "--timeout", "60"]
    if single:
        cmd.append("--single-cpu")
    cmd.extend(["--save", output, build/"hw40_judge", case, build/f"hw40_{mode}_submission"])
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=65)
    if p.returncode or not p.stdout.startswith("VALID "):
        raise RuntimeError(f"{mode} {p.stdout} {p.stderr}")
    data = dict(re.findall(r"(\w+)=([0-9.]+)", p.stdout + p.stderr))
    keys = ["sum_D", "max_C", "max_F", "V", "user_s", "system_s", "cpu_s", "wall_s", "rss_kib"]
    return dict(mode=mode, **{k: data[k] for k in keys}, within_1s=int(float(data["cpu_s"]) <= 1),
                reply_sha256=sha256(output.read_bytes()).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--group", choices=["regression", "budget", "idle"], default="regression")
    parser.add_argument("--repeats", type=int, default=1)
    parser.add_argument("--single-cpu", action="store_true", help="local diagnostic only")
    args = parser.parse_args()
    if not sys.platform.startswith("linux") or args.repeats < 1:
        parser.error("use Linux with positive repeats")
    modes = ["wire", "p3", "p4"]
    with args.csv.open("x", newline="") as stream, tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        case = folder/"live.in"
        writer = None
        for i, (tag, text) in enumerate(cases(args.group)):
            case.write_bytes(text.encode("ascii"))
            for trial in range(args.repeats):
                start = (i+trial) % len(modes)
                results = {}
                for mode in modes[start:] + modes[:start]:
                    output = folder / f"{i}-{trial}-{mode}.out"
                    row = measure(args.build.resolve(), mode, case, output, args.single_cpu)
                    results[mode] = row
                    record = dict(case=tag, repeat=trial, single_cpu=int(args.single_cpu), **row)
                    if writer is None:
                        writer = csv.DictWriter(stream, fieldnames=list(record), lineterminator="\n")
                        writer.writeheader()
                    writer.writerow(record)
                    stream.flush()
                if results["p3"]["reply_sha256"] != results["p4"]["reply_sha256"]:
                    print("different trace", tag, trial, flush=True)
                if args.group != "regression" or i % 25 == 0:
                    print(tag, trial, "P4 CPU", results["p4"]["cpu_s"], flush=True)


if __name__ == "__main__":
    main()
