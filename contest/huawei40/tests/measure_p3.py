"""Compare P2, P3 and an optional peer binary with the unchanged Linux judge."""

import argparse
import csv
from itertools import product
from pathlib import Path
import random
import sys
import tempfile

from compare import measure
from measure_p2 import encode, inputs


def holdout_jobs(seed):
    rng = random.Random(seed)
    jobs = []
    for i in range(32):
        n = rng.randint(6, 40)
        times = [rng.randint(1, 32) for _ in range(n)]
        edges = []
        for v in range(2, n + 1):
            if i % 4 == 0:  # fork with one final join
                parents = [1] if v < n else range(2, n)
            elif i % 4 == 1:
                parents = [v - 1]
            else:
                k = min(v - 1, rng.randint(1, 4))
                parents = sorted(rng.sample(range(1, v), k))
            edges.extend((u, v, rng.randint(1, 16)) for u in parents)
        jobs.append((times, edges))
    return jobs


def holdout():
    """36 independent workloads. Keep these seeds separate from P2's 0..11."""
    configs = product(((2, 1), (3, 3), (8, 4)), (1, 6), (0, 21))
    for i, ((cards, slots), factor, gap) in enumerate(configs):
        for seed in range(4000 + 3 * i, 4003 + 3 * i):
            jobs = holdout_jobs(seed)
            peak = max(sum(s for _, _, s in edges) for _, edges in jobs)
            caps = [factor * (peak * (cards - g) // cards) for g in range(cards)]
            name = f"hold_k{cards}b{slots}_x{factor}_gap{gap}_{seed}"
            yield name, encode(caps, slots, jobs, gap)


def limits():
    """Bounded CPU diagnostics: 32,000 kernels and either 1 or 2,000 arrivals."""
    for name, cards, slots, gap in (("burst", 64, 1, 1), ("crowded", 1, 128, 0),
                                   ("serial", 1, 1, 0)):
        lines = [f"2000 {cards} {slots}", " ".join(["15"] * cards)]
        if not gap:
            lines.append("0 2000")
        for i in range(2000):
            if gap:
                lines.append(f"{i} 1")
            lines.extend([f"{i + 1} 16 15", " ".join(["100"] * 16)])
            lines.extend(f"{j} {j + 1} 1" for j in range(1, 16))
        yield name, "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, nargs="?")
    parser.add_argument("csv", type=Path, nargs="?")
    parser.add_argument("--export", type=Path, help="write .in files to a new folder without running")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--holdout", action="store_true", help="use 36 fresh cases instead of P2's 67")
    group.add_argument("--limits", action="store_true", help="stress blocked queues and frequent arrivals")
    parser.add_argument("--focus", nargs="+", help="select case names (also gap, idle, late outside holdout)")
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--ablate", action="store_true", help="also run the three intermediate stages")
    parser.add_argument("--peer", type=Path, help="path to a separately built V2 executable")
    args = parser.parse_args()
    try:
        cases = dict(limits()) if args.limits else dict(holdout()) if args.holdout else inputs(args.focus)
        if (args.holdout or args.limits) and args.focus:
            cases = {name: cases[name] for name in args.focus}
    except KeyError as exc:
        parser.error(f"unknown case {exc}")
    if args.export:
        if args.build or args.csv or args.peer:
            parser.error("--export takes no build, CSV or peer argument")
        args.export.mkdir(parents=True)
        for name, data in cases.items():
            (args.export / f"{name}.in").write_bytes(data.encode("ascii"))
        return
    if not args.build or not args.csv or args.repeats < 1 or not sys.platform.startswith("linux"):
        parser.error("provide build, a new CSV path and positive --repeats on Linux, or use --export")

    commands = {"p2": ["hw40_p2_submission"], "p3": ["hw40_p3_submission"]}
    if args.ablate:
        for option in ("leaves", "split", "dynamic"):
            commands[option] = ["hw40_p3", f"--{option}"]
    if args.peer:
        if not args.peer.is_file():
            parser.error(f"missing peer executable {args.peer}")
        commands["v2"] = [args.peer.absolute()]
    modes = list(commands)
    fields = ["case", "repeat", "mode", "affinity", "user_s", "system_s", "cpu_s",
              "rss_kib", "within_1s", "sum_D", "max_C", "max_F", "V"]
    with tempfile.TemporaryDirectory() as tmp, args.csv.open("x", newline="") as out:
        writer = csv.DictWriter(out, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        for index, (name, data) in enumerate(sorted(cases.items())):
            case = Path(tmp) / f"{name}.in"
            case.write_bytes(data.encode("ascii"))
            for i in range(args.repeats):
                # Rotate across cases too when there are more modes than repeats.
                offset = (index + i) % len(modes)
                costs = {}
                for mode in modes[offset:] + modes[:offset]:
                    stats = measure(args.build, case, commands[mode], same_cpu=False)
                    writer.writerow(dict(case=name, repeat=i, mode=mode, **stats))
                    out.flush()
                    costs[mode] = int(stats["V"])
                # Online prefixes can differ. Record regressions and CPU overruns.
                print(name, i, costs, flush=True)


if __name__ == "__main__":
    main()
