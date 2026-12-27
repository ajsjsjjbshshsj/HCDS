"""Seeded small live cases for the independent interval checker."""
from pathlib import Path
from random import Random
import argparse
import csv

from special import Instance, graph, run


def random_case(seed):
    rng = Random(seed)
    cards = rng.choice((1, 2, 3, 4, 8, 16))
    width = rng.choice((1, 2, 4, 8))
    n = rng.randint(2, 24)
    gap = rng.choice((0, 0, 1, 5, 25))
    arrivals = sorted(rng.randrange(n)*gap for _ in range(n))
    jobs = [graph(rng, rng.randint(2, 42), a, rng.choice(["chain", "star", "tree", "dag"]))
            for a in arrivals]
    maximum = max(sum(w for _, _, w in edges) for _, _, edges in jobs)
    scales = [100] + sorted([rng.choice((1, 10, 35, 60, 85, 100))
                             for _ in range(cards-1)], reverse=True)
    caps = [max(1, maximum*x//100) for x in scales]
    return Instance(f"random-{seed}", caps, width, jobs, seed)


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("--solver", required=True, type=Path)
    cli.add_argument("--contest", type=Path, default=Path("/mnt/f/HCDS-huawei40/contest/huawei40"))
    cli.add_argument("--judge", required=True, type=Path)
    cli.add_argument("--output", required=True, type=Path)
    cli.add_argument("--count", default=200, type=int)
    args = cli.parse_args()
    assert __debug__
    args.timeout, args.single_cpu, args.profile = 15, False, False
    with args.output.open("x",newline="") as file:
        for i in range(args.count):
            seed = 488000+i
            c = random_case(seed)
            stats,_ = run(c,args.solver.resolve(),args,None)
            record = dict(seed=seed, n=len(c.jobs), nodes=c.nodes, cards=len(c.caps),
                          width=c.slots, last=c.last, **stats)
            if i==0:
                writer=csv.DictWriter(file, fieldnames=list(record))
                writer.writeheader()
            writer.writerow(record)
        print(args.count, "random cases passed")
