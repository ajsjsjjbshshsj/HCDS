"""Second pass over raw Step 8.7 clocks, independent of the summary implementation."""
import argparse
import csv
import gzip
from collections import defaultdict
from math import isclose
from pathlib import Path
from random import Random


# Fixed independently from the four rows in docs/step87_statistics.md.
TESTS = {
    ("primary", "tight.light.cache", "fast.light.cache"): 8707001,
    ("primary", "capacity.light.cache", "multi.light.cache"): 8707001,
    ("target", "lower.light.cache", "fast.light.cache"): 8707002,
    ("target", "lower.light.cache", "multi.light.cache"): 8707002,
}


def _check(ok, message):
    if not ok:
        raise ValueError(f"independent verification: {message}")


def _load(file, *fields):
    result = {}
    with file.open(encoding="ascii", newline="") as f:
        for row in csv.DictReader(f):
            key = tuple(row[k] for k in fields)
            _check(key not in result, f"duplicate {file.name} row {key}")
            result[key] = row
    _check(result, f"empty {file.name}")
    return result


def _compare(row, expected, key):
    for field, value in expected.items():
        actual = row[field]
        if isinstance(value, float):
            # Rational quantile indices here avoid rounding p * 19999 near its upper end.
            tolerance = 1e-11 if field.startswith(("ci_", "adjusted_")) else 1e-14
            ok = bool(actual) and isclose(float(actual), value, rel_tol=tolerance, abs_tol=1e-15)
        else:
            ok = actual == ("" if value is None else str(value))
        _check(ok, f"{key} {field} expected {value}, found {actual}")


def _mid(data):
    ordered = sorted(data)
    n = len(ordered)
    return (ordered[(n - 1) // 2] + ordered[n // 2]) / 2


def _bootstrap(points, seed):
    # Keep the sampled order, even when two draws have the same multiset of bases.
    # This path does not collapse draws or use the summary's cluster-index cache.
    blocks = defaultdict(list)
    for row in points:
        blocks[row["base"]].append(row["ratio"])
    bundles = [blocks[name] for name in sorted(blocks)]
    rng = Random(seed)
    medians = sorted(_mid(value for _ in bundles for value in rng.choice(bundles))
                     for _ in range(20_000))

    def percentile(numerator):
        # Denominator 320 covers both 1/40 and 1/(40 * 8) tails exactly.
        index, rem = divmod(numerator * (len(medians) - 1), 320)
        return (medians[index] * (320 - rem) + medians[index + 1] * rem) / 320

    return tuple(map(percentile, (8, 312, 1, 319)))


def _raw(directory):
    observations = defaultdict(dict)
    for p in (1, 2):
        with gzip.open(directory / f"timings{p}.csv.gz", "rt", encoding="ascii", newline="") as f:
            for row in csv.DictReader(f):
                key = row["case"], row["a"], row["b"]
                turn = p, int(row["round"])
                _check(int(row["process"]) == p and 1 <= turn[1] <= 10 and
                       turn not in observations[key], f"bad timing round {key}")
                x, y = int(row["a_ns"]), int(row["b_ns"])
                status = row["status"]
                _check(status in ("ok", "below_resolution") and min(x, y) >= 0
                       and (status != "ok" or min(x, y) > 0)
                       and row["a_trials"] == row["b_trials"] == "0", f"invalid measurement {key}")
                observations[key][turn] = (x, y, row["order"], status)
    return observations


def _estimate(samples, base):
    for p in (1, 2):
        orders = [obs[2] for (proc, _), obs in samples.items() if proc == p]
        _check(sorted(orders) == ["AB"] * 5 + ["BA"] * 5, "incomplete AB/BA timing")
    missing = sum(obs[3] != "ok" for obs in samples.values())
    case = dict(base=base, status="below_resolution" if missing else "ok",
                below_resolution=missing, a_records=0, b_records=0)
    if missing:
        return dict(case, a_ns=None, b_ns=None, ratio=None, delta_ns=None, ab=None, ba=None,
                    p1=None, p2=None, order_delta=None, process_delta=None)

    def medians(order=None, process=None):
        chosen = [obs for (p, _), obs in samples.items()
                  if (order is None or order == obs[2]) and (process is None or process == p)]
        return _mid(r[0] for r in chosen), _mid(r[1] for r in chosen)

    a, b = medians()
    case.update(a_ns=a, b_ns=b, ratio=a / b, delta_ns=a - b)
    for key, args in (("ab", ("AB",)), ("ba", ("BA",)), ("p1", (None, 1)), ("p2", (None, 2))):
        x, y = medians(*args)
        case[key] = x / y
    return dict(case, order_delta=case["ab"] - case["ba"], process_delta=case["p1"] - case["p2"])


def _strata(inputs):
    strata = defaultdict(list)
    for (name,), d in sorted(inputs.items()):
        if d["primary"] == "1":
            strata["primary"].append(name)
            if d["topology"] in {"last", "middle"} and int(d["degree"]) >= 16:
                strata["target"].append(name)
        elif d["family"] == "public":
            source, family, _ = d["group"].split("_", 2)
            _check(source == "public" and family in ("montage", "seismology"), "unknown source")
            strata[family].append(name)
        elif d["family"] == "small":
            strata["small"].append(name)
        else:
            _check(d["family"] == "join" and int(d["tasks"]) >= 500, "unknown workload")
            strata["large"].append(name)
    return strata


def _aggregate(rows, key):
    valid = [r for r in rows if r["status"] == "ok"]
    count = len(valid)
    bases = len({r["base"] for r in valid})
    worst = min(valid, key=lambda r: (r["ratio"], r["case"]), default={})
    loss = min((r for r in valid if r["delta_ns"] < 0),
               key=lambda r: (r["delta_ns"], r["case"]), default={})
    expected = dict(n=count, missing=len(rows) - count, n_bases=bases,
                    below_resolution=sum(r["below_resolution"] for r in rows),
                    better=sum(r["ratio"] > 1 for r in valid),
                    equal=sum(r["ratio"] == 1 for r in valid),
                    worse=sum(r["ratio"] < 1 for r in valid),
                    worst_case=worst.get("case"), worst_ratio=worst.get("ratio"),
                    worst_delta_ns=worst.get("delta_ns"), worst_loss_case=loss.get("case"),
                    worst_loss_ns=-loss["delta_ns"] if loss else (0 if count else None),
                    confirmatory=int(key in TESTS))
    for field in ("a_ns", "b_ns", "ratio", "delta_ns", "ab", "ba", "p1", "p2"):
        expected["median_" + field] = _mid(r[field] for r in valid) if valid else None
    if key in TESTS:
        intervals = (None,) * 4
        if count == len(rows) and bases >= 2:
            intervals = _bootstrap(valid, TESTS[key])
        expected.update(zip(("ci_low", "ci_high", "adjusted_low", "adjusted_high"), intervals))
    return expected


def verify_intervals(directory: Path):
    """Check every paired point and group summary, plus all confirmatory intervals."""
    reports = directory if (directory / "cases.csv").is_file() else directory.parent / "summary"
    inputs = _load(directory / "inputs.csv", "case")
    cases = _load(reports / "cases.csv", "case", "a", "b")
    groups = _load(reports / "groups.csv", "group", "a", "b")
    raw = _raw(directory)
    pairs = {(a, b) for _, a, b in raw}
    _check(raw.keys() == cases.keys() == {(i, a, b) for i, in inputs for a, b in pairs},
           "incomplete case comparisons")
    estimates = {}
    for key, samples in raw.items():
        point = _estimate(samples, inputs[key[:1]]["group"])
        _compare(cases[key], point, key)
        estimates[key] = dict(point, case=key[0])
    strata = _strata(inputs)
    _check(groups.keys() == {(g, a, b) for g in strata for a, b in pairs} and
           TESTS.keys() <= groups.keys(), "incomplete group comparisons or missing primary tests")
    for key, row in groups.items():
        g, a, b = key
        expected = _aggregate([estimates[i, a, b] for i in strata[g]], key)
        _compare(row, expected, key)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    verify_intervals(args.directory)
    print("verified paired observations, group extrema and four prespecified interval checks")
