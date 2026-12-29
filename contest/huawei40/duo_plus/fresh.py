"""Linux paired validation with 12 fresh families and 18 targeted stress samples.

Run after model selection. Requires the same verified p4-check input as Fusion.
Each named solver receives the same encoded sample, in rotating process order.
"""
import argparse
import csv
import fcntl
from hashlib import sha256
from pathlib import Path
from random import Random
import shutil
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "fusion" / "bench"
if not (TOOLS / "compare.py").is_file():
    TOOLS = ROOT / "bench"  # Staged working copy.
sys.path.insert(0, str(TOOLS))
from compare import run_one
from native import CACHE, CONTEST, prepare
from workloads import FAMILIES, encode, generated, suite_modules


def samples(bench, cases, offset=0):
    """Freeze seeds independently from solver outcomes and prior Duo draws."""
    assert len(FAMILIES) == 12
    for i, spec in enumerate(FAMILIES):
        seed = offset + 8732200 + 37 * i
        yield "general", spec[0], "fresh-" + spec[0], seed, generated(bench, seed, *spec)

    for j in range(6):
        seed = offset + 8733200 + j
        # Same shape as the high-loss two-card batch, with new job draws.
        case = cases.tight(80, 2, 8, seed)
        yield "targeted", "two-gpu", f"two-gpu-{j+1}", seed, case

    for j in range(6):
        seed = offset + 8734200 + j
        case = cases.tight(36, 4, 2, seed, tree=True)
        peak = case.caps[0]
        case.caps = [peak * part // 5 for part in (5, 4, 3, 2)]
        kind = "batch"
        if j >= 3:
            # Keep arrival randomness separate from DAG construction.
            times = Random(seed + 100000)
            arrivals = sorted(times.randint(1, 160) for _ in case.jobs[1:])
            case.jobs = [(t, d, edges) for t, (_, d, edges) in zip([0, *arrivals], case.jobs)]
            kind = "online"
        yield "targeted", "tight-tree", f"tight-tree-{kind}-{j%3+1}", seed, case

    for j in range(6):
        seed = offset + 8735200 + j
        if j < 3:
            case = cases.tight(360, 4, 8, seed)
            case.jobs = [(3 * i, d, edges) for i, (_, d, edges) in enumerate(case.jobs)]
            kind = "periodic"
        else:
            case = generated(bench, seed, "hot", "random", 420, 4, 3, "online", "tight")
            kind = "hot"
        yield "targeted", "dense", f"dense-{kind}-{j%3+1}", seed, case


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--solver", action="append", required=True, help="name=source.cpp, name=archive.zip or v2")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--runs", type=int, default=1)
    parser.add_argument("--new-seeds", action="store_true", help="Add 200000 to the original Nova seeds")
    args = parser.parse_args()
    if not __debug__ or args.runs < 1:
        parser.error("Enable Python assertions and use a positive run count")
    labels = [item.partition("=")[0] for item in args.solver]
    if len(set(labels)) != len(labels) or any(n in ("", "judge", "originals") for n in labels):
        parser.error("Provide unique, non-reserved solver names")
    CACHE.mkdir(parents=True, exist_ok=True)
    with (CACHE / "timing.lock").open("a") as lock, tempfile.TemporaryDirectory() as tmp:
        fcntl.flock(lock, fcntl.LOCK_EX)
        folder = Path(tmp)
        shutil.copyfile(CONTEST / "run.py", folder / "live.py")
        bench, cases, _ = suite_modules(folder)
        solvers = []
        for item in args.solver:
            name, _, file = item.partition("=")
            binaries = prepare(name, Path(file) if file else None)
            judge = binaries["judge"][0]
            solvers.append((name, *binaries[name]))
        seen = set()
        with args.out.open("x", newline="") as out:
            writer = None
            for i, (split, group, tag, seed, case) in enumerate(samples(bench, cases, 200000 if args.new_seeds else 0)):
                data = encode(case).encode("ascii")
                digest = sha256(data).hexdigest()
                assert digest not in seen
                seen.add(digest)
                (folder / "case.in").write_bytes(data)
                config = dict(suite="holdout", split=split, group=group, tag=tag, seed=seed,
                              n=len(case.jobs), cards=len(case.caps), slots=case.b,
                              caps=" ".join(map(str, case.caps)), last=case.jobs[-1][0],
                              nodes=sum(len(d) for _, d, _ in case.jobs),
                              edges=sum(len(e) for _, _, e in case.jobs), input_sha256=digest)
                for run in range(args.runs):
                    start = (i + run) % len(solvers)
                    for mode, exe, source_hash in solvers[start:] + solvers[:start]:
                        stats = run_one(folder, judge, exe, case)
                        row = dict(**config, mode=mode, trial=run + 1, **stats, source_sha256=source_hash)
                        if writer is None:
                            writer = csv.DictWriter(out, fieldnames=list(row), lineterminator="\n")
                            writer.writeheader()
                        writer.writerow(row)
                        out.flush()
                print("passed", tag, flush=True)
        assert len(seen) == 30


if __name__ == "__main__":
    main()
