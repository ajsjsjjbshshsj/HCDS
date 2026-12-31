"""Derive the immutable gates from paired prefix probes, independent of formal timings."""
import argparse
from collections import defaultdict
import csv
import gzip
from io import StringIO
from pathlib import Path
from statistics import mean, median

HERE = Path(__file__).resolve().parent
MODEL = HERE.parent / "cpp/src/adaptive_model.h"
DEFAULT = HERE / "step85"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def labels():
    result = {}
    with gzip.open(HERE / "step84/msvc/positions.csv.gz", "rt", encoding="ascii") as stream:
        for r in csv.DictReader(stream):
            if r["case"][0] == "C" or r["method"] != "fast" or r["checks"] != "LC":
                continue
            cut = r["action"] == "capacity"
            sub = int(r["subwindow"])
            result[r["case"], r["task"], r["processor"]] = (
                int(cut and not sub), sub, int(r["action"] == "numeric"))
    return result


def prefixes(stream, expected):
    grouped = defaultdict(dict)
    bins = {}
    for r in csv.DictReader(stream):
        key = r["case"], r["task"], r["processor"]
        b, rep = int(r["bin"]), int(r["round"])
        hit = tuple(int(r[k]) for k in ("hit1", "hit2", "numeric"))
        require(key in expected and hit == expected[key], f"fixed witness mismatch {key}")
        require(0 <= b < 64 and bins.setdefault(key, b) == b and r["batch"] == "8", "probe setup")
        require(0 <= rep < 6 and rep not in grouped[key], "invalid or duplicate probe")
        times = [int(r[k]) for k in ("c0", "c1", "c2", "t0", "t1", "t2")]
        require(min(times) >= 0, "negative time")
        grouped[key][rep] = times
    require(grouped.keys() == expected.keys(), "missing calibration position")
    samples = defaultdict(list)
    for key, rows in grouped.items():
        require(len(rows) == 6, "missing repetition")
        values = [median(col) / 8 for col in zip(*rows.values())]
        hit1, hit2, numeric = expected[key]
        for k, y in [(1, hit1), (2, hit2)]:
            if k == 2 and (hit1 or numeric):
                continue
            samples[key[0][-4:], k, bins[key]].append((
                y, max(0, values[3] - values[0]) if y else 0,
                values[k] - values[k - 1], values[k + 2] - values[k + 3]))
    return bins, samples


def estimate(items):
    n = len(items)
    hits = sum(t[0] for t in items)
    saved = sum(t[1] for t in items) / hits if hits else 0
    cost = max(0, mean(t[2] for t in items)) if n else 0
    gain = saved * hits / n - cost if n else 0
    observed = mean(t[3] for t in items) if n else 0
    return n, hits, saved, cost, gain, observed


def render(samples):
    buf = StringIO()
    out = csv.writer(buf, lineterminator="\n")
    out.writerow("stage,bin,n,hits,saved_ns,check_ns,gain_ns,observed_ns,benefit,predict,"
                 "other_n,other_hits,other_observed_ns,other_error_ns".split(","))
    predicted, enabled = [0, 0], [0, 0]
    for k in (1, 2):
        for b in range(64):
            n, hits, saved, cost, gain, actual = estimate(samples.get(("6100", k, b), []))
            other, more_hits, _, _, _, observed = estimate(samples.get(("6101", k, b), []))
            on = n >= 32 and hits > 0 and gain > 0
            predict = n >= 32 and hits * 4 >= n
            enabled[k-1] |= int(on) << b
            predicted[k-1] |= int(predict) << b
            out.writerow([k, b, n, hits, saved if hits else "", cost if n else "", gain if n else "",
                          actual if n else "", int(on), int(predict), other, more_hits,
                          observed if other else "", gain - observed if n and other else ""])
    header = ("#pragma once\n\n#include <cstdint>\n\nnamespace hcds::detail {\n"
              "// Frozen on development seed 6100. Rebuild via examples/calibrate_step85.py.\n")
    for name, masks in (("predicted", predicted), ("benefit", enabled)):
        bits = ", ".join(f"0x{mask:016x}ULL" for mask in masks)
        header += f"inline constexpr std::uint64_t {name}_mask[] = {{{bits}}};\n"
    return header + "}  // namespace hcds::detail\n", buf.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generate", type=Path, help="new diagnostic CSV")
    parser.add_argument("--output", type=Path, help="new directory, never overwrite a frozen model")
    args = parser.parse_args()
    require(bool(args.generate) == bool(args.output), "pass --generate and --output together")
    if args.generate:
        raw = args.generate.read_bytes().replace(b"\r\n", b"\n")
    else:
        raw = gzip.decompress((DEFAULT / "probes.csv.gz").read_bytes())
    bins, samples = prefixes(StringIO(raw.decode("ascii")), labels())
    header, summary = render(samples)
    if args.generate:
        args.output.mkdir(parents=True, exist_ok=False)
        (args.output / "probes.csv.gz").write_bytes(gzip.compress(raw, mtime=0))
        (args.output / "adaptive_model.h").write_text(header, encoding="ascii", newline="\n")
        (args.output / "model.csv").write_text(summary, encoding="ascii", newline="\n")
    else:
        require(header == MODEL.read_text(encoding="ascii"), "changed gate model")
        require(summary == (DEFAULT / "model.csv").read_text(encoding="ascii"), "changed calibration")
        for build in ("msvc", "gcc"):
            seen = set()
            with gzip.open(DEFAULT / build / "positions.csv.gz", "rt", encoding="ascii") as f:
                for row in csv.DictReader(f):
                    if row["method"] == "always" and row["case"][0] != "C":
                        key = row["case"], row["task"], row["processor"]
                        require(key not in seen and bins[key] == int(row["bin1"]), "changed bin")
                        seen.add(key)
            require(seen == bins.keys(), "changed opportunities")
    print("paired prefixes", len(bins))
    print(header)


if __name__ == "__main__":
    main()
