"""Case generation and second checker. Does not depend on candidate performance."""
from zipfile import ZipFile
import importlib
import json
import random
import sys
from native import verified

# Contrasting arrival patterns, graph structures and available resource ratios.
# One training draw and two reserved draws per family.
FAMILIES = [
    ("serial",   "chain",  90,  1,  1, "batch",  "tight"),
    ("fission",  "wide",   48,  9,  1, "batch",  "loose"),
    ("fan-in",   "join",   70,  3,  3, "wave",   "skew"),
    ("short",    "mixed", 220,  5,  2, "online", "tight"),
    ("hetero",   "join",  180,  8,  2, "batch",  "skew"),
    ("hot",      "random",420,  4,  3, "online", "tight"),
    ("sparse",   "random",250,  4,  2, "sparse", "tight"),
    ("broad",    "wide",  310,  4, 12, "wave",   "tight"),
    ("rapid",    "random",900, 14,  4, "online", "loose"),
    ("loaded",   "random",440,  5,  6, "batch",  "tight"),
    ("variable", "mixed", 420,  2,  3, "wave",   "loose"),
    ("deep",     "chain",  30,  3,  4, "wave",   "skew"),
]

# Two further measurements per program on small and large cases where clock
# limits or online workload can influence branching. Keep IDs from the first run.
REPEATED = {"small-01", "small-48", "memory-06", "scale-06",
            "extra-03", "holdout-08", "holdout-12", "train-hot-1",
            "test-sparse-2", "test-loaded-1", "test-rapid-1", "test-broad-2"}


def suite_modules(folder):
    with ZipFile(verified("data")) as z:
        for name in ("bench.py", "cases.py"):
            (folder/name).write_bytes(z.read("p4-check/"+name))
        rows = [json.loads(line) for line in z.read("p4-check/results.jsonl").splitlines()]
    assert len(rows) == 86
    sys.path.insert(0, str(folder))
    return importlib.import_module("bench"), importlib.import_module("cases"), rows


def dataset(folder, requested):
    bench, cases, rows = suite_modules(folder)
    if requested in ("old", "all", "repeat"):
        named = dict(cases.cases())
        named.update(cases.extra())
        named.update(cases.unseen())
        for r in rows:
            tag = r["id"]
            if requested == "repeat" and tag not in REPEATED:
                continue
            if r["tag"]:
                example = named[r["tag"]]
            else:
                factory = cases.scaled if r["section"] == "scale" else cases.tight
                example = factory(*r["config"])
            yield "old", r["section"], tag, r["tag"] or str(r["config"]), example
    for name, draws, start in [("train", 1, 730300), ("holdout", 2, 9601900)]:
        if requested not in ("all", "repeat", name):
            continue
        for offset, spec in enumerate(FAMILIES):
            for d in range(draws):
                base = "train" if name == "train" else "test"
                tag = f"{base}-{spec[0]}-{d+1}"
                if requested == "repeat" and tag not in REPEATED:
                    continue
                seed = start + 31*offset + d
                yield name, spec[0], tag, str(seed), generated(bench, seed, *spec)


def generated(bench, seed, family, graph, jobs, cards, slots, timing, pressure):
    r = random.Random(seed)
    jobs = r.randrange(9*jobs//10, 11*jobs//10+1)
    arrival = 0
    tasks = []
    for i in range(jobs):
        if i and timing == "online":
            arrival += r.randint(1, 6 if family == "rapid" else 2)
        if i and timing == "sparse":
            arrival += r.randint(15, 43)
        if i and timing == "wave" and i % 11 == 0:
            arrival += r.randint(20, 100)
        if graph == "chain":
            n = r.randint(150, 350) if family == "deep" else r.randint(3, 40)
        elif graph == "mixed":
            n = r.randint(30, 50) if r.random() < .08 else r.randint(3, 9)
        else:
            n = r.randint(6, 25)
        lengths = [r.randint(1, 16) for _ in range(n)]
        if graph == "mixed" and n >= 30:
            lengths = [x * 7 for x in lengths]
        if graph == "join":
            links = [(1, v) for v in range(2, n)] + [(v, n) for v in range(2, n)]
        elif graph == "wide":
            links = [(1, v) for v in range(2, n+1)]
        elif graph == "chain":
            links = [(v-1, v) for v in range(2, n+1)]
        else:
            links = []
            for v in range(2, n+1):
                count = min(v-1, r.choice((1, 1, 1, 2, 2, 3)))
                links.extend((u, v) for u in sorted(r.sample(range(1, v), count)))
        edges = [(u, v, r.randint(1, 20)) for u, v in links]
        tasks.append((arrival, lengths, edges))
    size = [sum(z for u, v, z in edges) for t, ds, edges in tasks]
    biggest = max(size)
    if pressure == "loose":
        caps = [sum(size)] * cards
    elif pressure == "skew":
        caps = [max(1, biggest//(1+i*i)) for i in range(cards)]
    else:
        caps = [biggest*(4*cards - 3*i)//(4*cards) for i in range(cards)]
    return bench.Case(caps, slots, tasks)


def encode(c):
    """Like the attachment's Case.input(), indexing jobs once, not per empty step."""
    out = [f"{len(c.jobs)} {len(c.caps)} {c.b}", " ".join(map(str, c.caps))]
    i = 0
    for t in range(c.jobs[-1][0]+1):
        begin = i
        while i < len(c.jobs) and c.jobs[i][0] == t:
            i += 1
        out.append(f"{t} {i-begin}")
        for j in range(begin, i):
            _, durations, edges = c.jobs[j]
            out.append(f"{j+1} {len(durations)} {len(edges)}")
            out.append(" ".join(map(str, durations)))
            out.extend(f"{u} {v} {z}" for u, v, z in edges)
    assert i == len(c.jobs)
    return "\n".join(out) + "\n"
