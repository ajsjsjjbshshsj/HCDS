"""Compare actual P1.1 and P2 ZIP builds on the same 67 inputs or export the suite."""

import argparse
import csv
from pathlib import Path
import random
import sys
import tempfile

from compare import ROOT, measure
import stress


def encode(capacities, slots, jobs, interval=0):
    # Six groups of four in the staggered workload, one group otherwise.
    size = 4 if interval else len(jobs)
    lines = [f"{len(jobs)} {len(capacities)} {slots}", " ".join(map(str, capacities))]
    for i, (durations, edges) in enumerate(jobs):
        if i % size == 0:
            lines.append(f"{i // size * interval} {min(size, len(jobs) - i)}")
        lines.extend([f"{i + 1} {len(durations)} {len(edges)}", " ".join(map(str, durations))])
        lines.extend(f"{u} {v} {s}" for u, v, s in edges)
    return "\n".join(lines) + "\n"


def random_jobs(seed):
    rng = random.Random(seed)
    jobs = []
    for _ in range(24):
        n = rng.randint(5, 18)
        durations = [rng.randint(1, 20) for _ in range(n)]
        edges = []
        for v in range(2, n + 1):
            count = min(v - 1, rng.choice([1, 1, 1, 2, 3]))
            for u in sorted(rng.sample(range(1, v), count)):
                edges.append((u, v, rng.randint(1, 5)))
        jobs.append((durations, edges))
    return jobs


def suite():
    # Freeze the original example names so adding examples cannot change the benchmark.
    for name in ("balance", "fork_late", "headroom", "partial", "regression", "sample",
                 "slots", "tight"):
        yield "old_" + name, (ROOT / "examples" / f"{name}.in").read_text(encoding="ascii")

    def chain(durations):
        return durations, [(i, i + 1, 1) for i in range(1, len(durations))]

    yield "check_priority", encode([2], 1, [chain([9, 1]), chain([1, 1])])
    yield "check_wait", encode([2], 1, [chain([1, 9])] * 2)
    fork = [(1, 2, 1), (1, 3, 1)]
    yield "check_path", encode([8], 2, [([1, 4, 4, 4, 10], fork + [(1, 4, 1), (4, 5, 1)])])
    yield "check_fork", encode([2, 2], 1, [([1, 10, 10], fork)])
    yield "check_join", encode([4, 4], 1, [([1, 10, 10, 1], fork + [(2, 4, 1), (3, 4, 1)])])
    yield "check_memory", encode([6], 2, [chain([2] * 7)] * 2)
    yield "check_stall", encode([10], 2, [
        ([1] * 3, [(1, 2, 6), (2, 3, 4)]), ([1] * 3, [(1, 2, 4), (2, 3, 6)])])

    for seed in range(12):
        jobs = random_jobs(seed)
        m = max(sum(s for _, _, s in edges) for _, edges in jobs)
        for prefix, factor in (("", 1), ("room", 100)):
            capacities = [v * factor for v in (m, 3 * m // 4, m // 2, m // 3)]
            for name, gap in (("batch", 0), ("online", 18)):
                yield f"{prefix}{name}_{seed:02}", encode(capacities, 2, jobs, gap)

    # The four original stress inputs were generated on Windows. Preserve their bytes.
    yield "stress_long", stress.chain(400, 0).replace("\n", "\r\n")
    for name, count, n in (("dense", 711, 45), ("wide", 64, 500), ("many", 2000, 16)):
        yield "stress_" + name, stress.graphs(count, n, name == "wide").replace("\n", "\r\n")


def inputs(focus):
    extra = {
        "idle": "1 1 1\n1\n500000 1\n1 2 1\n1 1\n1 2 1\n",
        "late": stress.chain(350, 500000),
        "gap": "1 1 1\n1\n50000 1\n1 2 1\n1 1\n1 2 1\n",
    }
    if not focus:
        return dict(suite())
    if not set(focus) <= extra.keys():
        extra.update(suite())
    return {name: extra[name] for name in focus}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, nargs="?")
    parser.add_argument("csv", type=Path, nargs="?")
    parser.add_argument("--export", type=Path, help="write .in files to a new folder without running")
    parser.add_argument("--focus", nargs="+", help="case names, including optional idle, late, gap")
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--ablate", action="store_true", help="also run the four matched controls")
    args = parser.parse_args()
    try:
        cases = inputs(args.focus)
    except KeyError as exc:
        parser.error(f"unknown case {exc}")
    if args.export:
        if args.build or args.csv:
            parser.error("--export takes no build or CSV arguments")
        args.export.mkdir(parents=True)
        for name, data in cases.items():
            (args.export / f"{name}.in").write_bytes(data.encode("ascii"))
        return
    if not args.build or not args.csv or args.repeats < 1 or not sys.platform.startswith("linux"):
        parser.error("provide build, a new CSV path and positive --repeats on Linux, or use --export")
    commands = {"p1-1": ["hw40_p1_submission"], "p2": ["hw40_p2_submission"]}
    if args.ablate:
        for option in ("rebuild", "priority", "paths", "single"):
            commands[option] = ["hw40_p2", f"--{option}"]
    modes = list(commands)
    columns = ["case", "repeat", "mode", "affinity", "user_s", "system_s", "cpu_s",
               "rss_kib", "within_1s", "sum_D", "max_C", "max_F", "V"]
    with tempfile.TemporaryDirectory() as tmp, args.csv.open("x", newline="") as out:
        writer = csv.DictWriter(out, fieldnames=columns, lineterminator="\n")
        writer.writeheader()
        for name, data in sorted(cases.items()):
            case = Path(tmp) / f"{name}.in"
            case.write_bytes(data.encode("ascii"))
            for i in range(args.repeats):
                offset = i % len(modes)
                costs = {}
                for mode in modes[offset:] + modes[:offset]:
                    stats = measure(args.build, case, commands[mode], same_cpu=False)
                    writer.writerow(dict(case=name, repeat=i, mode=mode, **stats))
                    out.flush()
                    costs[mode] = int(stats["V"])
                # The selected plan must beat or tie the same committed P1.1 fallback.
                if costs["p2"] > costs["p1-1"]:
                    raise RuntimeError(f"{name} repeat {i}: P2 regressed relative to P1.1")
                # Budget cutoffs can change the winning P2 candidate. Keep every sample.
                print(name, i, costs, flush=True)


if __name__ == "__main__":
    main()
