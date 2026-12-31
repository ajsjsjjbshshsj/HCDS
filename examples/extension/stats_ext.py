"""Paired scheduling times for one host. Requires verified raw clocks and plan audits."""
from collections import Counter, defaultdict
from itertools import chain
from math import isclose
from random import Random
from statistics import median


REPLICATES = 20_000
MAIN = (("fast", "compact"), ("tight", "compact"), ("capacity", "select"), ("fast", "select"))
ADJUSTED_TAIL = 0.025 / (2 * len(MAIN))
SEEDS = {"join": 8807001, "small": 8807002, "large": 8807003, "public": 8807004,
         "join_p8": 8807005, "join_p16": 8807006, "join_p32": 8807007}


def _require(ok, message):
    if not ok:
        raise ValueError(message)


def _design(manifest):
    groups = defaultdict(list)
    bases, families = {}, {}
    for r in manifest:
        name, base, family = r["case"], r["group"], r["family"]
        _require(name and base and family and name not in bases, "invalid or duplicate configuration")
        _require(families.setdefault(base, family) == family, f"inconsistent family for {base}")
        bases[name] = base
        groups[family].append(name)
        if family == "join":
            by_size = "join_p" + str(r["processors"])
            _require(by_size in SEEDS, "unexpected processor count for join")
            groups[by_size].append(name)
        elif family not in ("small", "large"):
            _require(family not in SEEDS, "application name collides with a reserved stratum")
            groups["public"].append(name)

    for key, members in groups.items():
        sizes = Counter(bases[c] for c in members)
        _require(len(set(sizes.values())) == 1, f"unequal number of variants in {key}")
    seeds = dict(SEEDS)
    for index, key in enumerate(sorted(groups.keys() - SEEDS.keys())):
        seeds[key] = 8807101 + index
    return bases, groups, seeds


def _case(key, base, sample):
    name, a, b = key
    seen = set()
    counts = Counter()
    subsets = defaultdict(list)
    for row in sample:
        proc, turn, order = int(row["process"]), int(row["round"]), row["order"]
        _require(0 <= turn < 10 and (proc, turn) not in seen, f"invalid or duplicate round for {key}")
        seen.add((proc, turn))
        counts[proc, order] += 1
        left, right = int(row["a_ns"]), int(row["b_ns"])
        _require(min(left, right) > 0 and row.get("status", "ok") == "ok", f"invalid timing for {key}")
        for k in ("all", proc, order):
            subsets[k].append((left, right))
    _require(counts == {(p, o): 5 for p in (1, 2) for o in ("AB", "BA")},
             f"incomplete or unbalanced timing for {key}")

    def endpoints(k):
        x, y = zip(*subsets[k])
        return median(x), median(y)

    def ratio(k):
        x, y = endpoints(k)
        return x / y

    # BA changes execution order only. Retain the A/B numerator throughout.
    x, y = endpoints("all")
    ab, ba, p1, p2 = map(ratio, ("AB", "BA", 1, 2))
    return dict(case=name, base=base, a=a, b=b, a_ns=x, b_ns=y, ratio=x/y, delta_ns=x-y,
                ab=ab, ba=ba, p1=p1, p2=p2, order_delta=ab-ba, process_delta=p1-p2)


def _quantile(values, p):
    pos = (len(values)-1) * p
    i = int(pos)
    return values[i] if pos == i else values[i] + (pos-i) * (values[i+1]-values[i])


def _intervals(clusters, draws, main):
    if not draws:
        return None, None, None, None
    samples = []
    for indices, weight in draws.items():
        value = median(chain.from_iterable(clusters[i] for i in indices))
        samples.extend([value] * weight)
    samples.sort()
    low, high = (_quantile(samples, p) for p in (0.025, 0.975))
    if not main:
        return low, high, None, None
    return low, high, _quantile(samples, ADJUSTED_TAIL), _quantile(samples, 1-ADJUSTED_TAIL)


def _aggregate(group, pair, records, draws, main, guard):
    a, b = pair
    ratios = sorted(r["ratio"] for r in records)
    clusters = defaultdict(list)
    for r in records:
        clusters[r["base"]].append(r["ratio"])
    lo, hi, adj_lo, adj_hi = _intervals([clusters[k] for k in sorted(clusters)], draws, main)
    worst = min(records, key=lambda r: (r["ratio"], r["case"]))
    loss = min((r for r in records if r["delta_ns"] < 0),
               key=lambda r: (r["delta_ns"], r["case"]), default=None)
    result = dict(group=group, a=a, b=b, n=len(records), n_bases=len(clusters),
                  better=sum(v > 1 for v in ratios), equal=ratios.count(1),
                  worse=sum(v < 1 for v in ratios), ratio_q1=_quantile(ratios, .25),
                  median_ratio=median(ratios), ratio_q3=_quantile(ratios, .75))
    for field in ("a_ns", "b_ns", "delta_ns", "ab", "ba", "p1", "p2"):
        result["median_"+field] = median(r[field] for r in records)
    for field, x, y in (("order_flip", "ab", "ba"), ("process_flip", "p1", "p2")):
        result[field] = sum(r[x] < 1 < r[y] or r[y] < 1 < r[x] for r in records)
    small_med, small_min = (median(guard), min(guard)) if guard else (None, None)
    safe = bool(guard) and small_med >= 1/1.05 and small_min >= 1/1.20
    return dict(result, worst_case=worst["case"], worst_ratio=worst["ratio"],
                worst_delta_ns=worst["delta_ns"], worst_loss_case=loss["case"] if loss else None,
                worst_loss_ns=-loss["delta_ns"] if loss else 0,
                ci_low=lo, ci_high=hi, adjusted_low=adj_lo, adjusted_high=adj_hi,
                confirmatory=int(main), small_median=small_med, small_worst=small_min,
                small_ok=int(safe), passes=int(safe and adj_lo is not None and adj_lo > 1) if main else None)


def analyze(rows, manifest, *, confirmatory=True):
    """Return case and stratum records. Set confirmatory=False for exploratory builds."""
    bases, groups, seeds = _design(manifest)
    samples = defaultdict(list)
    pairs = set()
    for r in rows:
        name, a, b = r["case"], r["a"], r["b"]
        _require(name in bases and a and b and a != b, "unknown configuration or invalid pair")
        samples[name, a, b].append(r)
        pairs.add((a, b))
    _require(pairs and len(samples) == len(bases) * len(pairs), "incomplete paired design")
    cases = {k: _case(k, bases[k[0]], sample) for k, sample in sorted(samples.items())}
    summary = []
    for group in sorted(groups):
        names = sorted(groups[group])
        n = len({bases[name] for name in names})
        # Preserve draw multiplicity while avoiding repeated work on tiny strata.
        rng = Random(seeds[group])
        draws = Counter(tuple(sorted(rng.randrange(n) for _ in range(n)))
                        for _ in range(REPLICATES)) if n >= 2 else {}
        for a, b in sorted(pairs):
            guard = [cases[k, a, b]["ratio"] for k in groups.get("small", ())]
            subjects = [cases[k, a, b] for k in names]
            main = confirmatory and group == "join" and (a, b) in MAIN
            summary.append(_aggregate(group, (a, b), subjects, draws, main, guard))
    return list(cases.values()), summary


def verify_main_intervals(rows, manifest, summary):
    """Rebuild the four main intervals directly from raw times, without shared estimators."""
    ids = {r["case"]: r["group"] for r in manifest if r["family"] == "join"}
    by_key = defaultdict(list)
    for r in rows:
        pair = r["a"], r["b"]
        if pair in MAIN and r["case"] in ids:
            by_key[pair, r["case"]].append((int(r["a_ns"]), int(r["b_ns"])))
    estimates = [r for r in summary if int(r["confirmatory"])]
    _require(len(estimates) == 4 and {(r["a"], r["b"]) for r in estimates} == set(MAIN),
             "missing confirmatory contrasts")

    def midpoint(values):
        k = len(values)
        ordered = sorted(values)
        return (ordered[(k-1)//2] + ordered[k//2])/2

    for row in estimates:
        data = defaultdict(list)
        for name, base in ids.items():
            pairs = by_key[(row["a"], row["b"]), name]
            _require(len(pairs) == 20, f"incomplete timing for {name}")
            x, y = zip(*pairs)
            data[base].append(midpoint(x)/midpoint(y))
        keys = sorted(data)
        _require(row["group"] == "join" and len(keys) >= 2, "invalid confirmatory stratum")
        expected = {"median_ratio": midpoint([v for values in data.values() for v in values])}
        rng = Random(8807001)
        stats = []
        for _ in range(20_000):
            selected = []
            for _ in keys:
                selected.extend(data[rng.choice(keys)])
            stats.append(midpoint(selected))
        stats.sort()
        # Exact interpolation weights over 19,999 gaps, computed as rational quantiles.
        for field, numerator, denominator in (("ci_low", 1, 40), ("ci_high", 39, 40),
                                              ("adjusted_low", 1, 320), ("adjusted_high", 319, 320)):
            i, remainder = divmod(numerator * 19_999, denominator)
            expected[field] = ((denominator-remainder)*stats[i] + remainder*stats[i+1])/denominator
        for field, value in expected.items():
            _require(isclose(float(row[field]), value, rel_tol=1e-11, abs_tol=1e-12),
                     f"independent verification failed for {row['a']}/{row['b']} {field}")
