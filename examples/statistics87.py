"""Prespecified paired estimators and DAG-clustered intervals for Step 8.7."""
from collections import Counter, defaultdict
from random import Random
from statistics import median

from summarize_step82 import per_group, require


SEEDS = dict(primary=8707001, target=8707002, small=8707003,
             montage=8707004, seismology=8707005, large=8707006)
REPLICATES = 20_000
PRIMARY = {
    ("primary", "tight.light.cache", "fast.light.cache"),
    ("primary", "capacity.light.cache", "multi.light.cache"),
    ("target", "lower.light.cache", "fast.light.cache"),
    ("target", "lower.light.cache", "multi.light.cache"),
}
# Both builds belong to the same family of prespecified comparisons.
TESTS = 2 * len(PRIMARY)


def strata(inputs):
    """Group by frozen design factors, without looking at timing or pruning."""
    groups = {g: [] for g in SEEDS}
    families = {}
    for key, info in sorted(inputs.items()):
        base, family = info["group"], info["family"]
        require(base and families.setdefault(base, family) == family, "inconsistent base family")
        if info["primary"] == "1":
            require(family == "join", "unexpected primary family")
            groups["primary"].append(key)
            if int(info["degree"]) >= 16 and info["topology"] in ("last", "middle"):
                groups["target"].append(key)
            continue
        require(info["primary"] == "0", "unexpected primary flag")
        if family == "small":
            groups["small"].append(key)
        elif family == "public" and base.startswith("public_montage_"):
            groups["montage"].append(key)
        elif family == "public" and base.startswith("public_seismology_"):
            groups["seismology"].append(key)
        elif family == "join" and int(info["tasks"]) >= 500:
            groups["large"].append(key)
        else:
            raise ValueError(f"unregistered source for {key}")
    return {g: ids for g, ids in groups.items() if ids}


def _case(key, base, rows):
    name, a, b = key
    rounds = set()
    balance = Counter()
    data = []
    censored = 0
    for r in rows:
        process, turn, order = int(r["process"]), int(r["round"]), r["order"]
        require(1 <= turn <= 10 and (process, turn) not in rounds, f"invalid round for {key}")
        rounds.add((process, turn))
        balance[process, order] += 1
        x, y = int(r["a_ns"]), int(r["b_ns"])
        status = r["status"]
        require(status in ("ok", "below_resolution") and min(x, y) >= 0 and
                (status != "ok" or min(x, y) > 0), f"failed timing for {key}")
        require(int(r["a_trials"]) == int(r["b_trials"]) == 0, "non-light output")
        censored += status == "below_resolution"
        data.append((process, order, x, y))
    require(balance == {(p, o): 5 for p in (1, 2) for o in ("AB", "BA")},
            f"incomplete or unbalanced timing for {key}")
    result = dict(case=name, base=base, a=a, b=b, a_records=0, b_records=0,
                  below_resolution=censored, status="below_resolution" if censored else "ok")
    if censored:
        return dict(result, ratio=None, delta_ns=None, ab=None, ba=None, order_delta=None,
                    p1=None, p2=None, process_delta=None, a_ns=None, b_ns=None)

    # Each endpoint has a separate median, computed on the same set of paired rounds.
    def endpoints(sample):
        return median(r[2] for r in sample), median(r[3] for r in sample)

    def subset(index, value):
        left, right = endpoints([r for r in data if r[index] == value])
        return left / right

    x, y = endpoints(data)
    ab, ba = subset(1, "AB"), subset(1, "BA")
    p1, p2 = subset(0, 1), subset(0, 2)
    return dict(result, ratio=x / y, delta_ns=x - y, ab=ab, ba=ba, order_delta=ab - ba,
                p1=p1, p2=p2, process_delta=p1 - p2, a_ns=x, b_ns=y)


def _draws(n, seed):
    # Share indices across contrasts and collapse repeated draws on small public sets.
    rng = Random(seed)
    return Counter(tuple(sorted(rng.randrange(n) for _ in range(n))) for _ in range(REPLICATES))


def _percentile(ordered, p):
    index = p * (len(ordered) - 1)
    lower = int(index)
    frac = index - lower
    if not frac:
        return ordered[lower]
    return ordered[lower] + frac * (ordered[lower + 1] - ordered[lower])


def _intervals(rows, draws, confirmatory):
    clusters = defaultdict(list)
    for r in rows:
        clusters[r["base"]].append(r["ratio"])
    values = [clusters[g] for g in sorted(clusters)]
    samples = []
    for draw, count in draws.items():
        # All variants of the selected base travel together, including on repeat draws.
        ratio = median(v for index in draw for v in values[index])
        samples.extend([ratio] * count)
    samples.sort()
    low, high = _percentile(samples, 0.025), _percentile(samples, 0.975)
    if not confirmatory:
        return low, high, None, None
    tail = 0.025 / TESTS
    return low, high, _percentile(samples, tail), _percentile(samples, 1 - tail)


def _group(group, a, b, rows, draws):
    stats = per_group(group, a, b, rows)
    valid = [r for r in rows if r["status"] == "ok"]
    stats["n_bases"] = len({r["base"] for r in valid})
    for field in ("a_ns", "b_ns"):
        stats[f"median_{field}"] = median(r[field] for r in valid) if valid else None
    loss = min((r for r in valid if r["delta_ns"] < 0), key=lambda r: r["delta_ns"], default=None)
    stats["worst_loss_case"] = loss["case"] if loss else None
    stats["worst_loss_ns"] = -loss["delta_ns"] if loss else (0 if valid else None)
    stats["confirmatory"] = int((group, a, b) in PRIMARY)
    intervals = (None,) * 4
    if not stats["missing"] and stats["n_bases"] >= 2:
        intervals = _intervals(rows, draws, stats["confirmatory"])
    stats["ci_low"], stats["ci_high"], stats["adjusted_low"], stats["adjusted_high"] = intervals
    return stats


def summarize(inputs, timings):
    """Compute one build's paired tables after protocol and clock validation."""
    samples = defaultdict(list)
    contrasts = set()
    for row in timings:
        name, a, b = row["case"], row["a"], row["b"]
        require(name in inputs and a != b, "unknown case or invalid comparison")
        samples[name, a, b].append(row)
        contrasts.add((a, b))
    require(contrasts and len(samples) == len(inputs) * len(contrasts), "incomplete comparisons")
    cases = {k: _case(k, inputs[k[0]]["group"], rows) for k, rows in sorted(samples.items())}
    groups = []
    for group, names in strata(inputs).items():
        n = len({inputs[i]["group"] for i in names})
        draws = _draws(n, SEEDS[group]) if n >= 2 else {}
        for a, b in sorted(contrasts):
            groups.append(_group(group, a, b, [cases[i, a, b] for i in names], draws))
    return list(cases.values()), groups
