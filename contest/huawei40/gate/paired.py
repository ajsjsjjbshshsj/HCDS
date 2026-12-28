"""Compare nine P4/P5 settings on a single pre-FGD plan per input.

Each digit denotes off (0), Gate (1) or original FGD (2). Keep the original
prefix and initial probes, then remove the time cutoff only for fragmentation.
This diagnostic exits after that step and is unsuitable for CPU measurements.
"""
import csv
import fcntl
from hashlib import sha256
from io import BytesIO
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "fusion/bench"))
from native import CACHE, prepare, source
from workloads import dataset, encode

COLUMNS = ["prior"] + [f"p{four}{five}" for four in range(3) for five in range(3)]


def instrument(code, trace=False):
    signature = "void fragmentation(double until, int units) {"
    mark = "            if (Fgd::enabled) {"
    end = "            for (int k = 1; k <= std::min(base.waiting, 35)"
    changes = {
        signature: "void fragmentation(double until, int units, int four, int five) {",
        "sim.fgd.four = GateFour;": "sim.fgd.four = four;",
        "sim.fgd.five = GateFive;": "sim.fgd.five = five;",
    }
    if trace:
        anchor = "            sim.fgd.strength = .45 + .27 * ((a * 3) % 5);"
        changes[anchor] = r"""
            if (four == 1 && five == 1 && a == 0)
                std::fprintf(stderr, "SET %d %d %d %d %d %d %.10g %.10g %d %d %d\n",
                    int(alternate), !!(sim.fgd.mask & Fgd::Forecast), sim.fgd.five,
                    p.num_gpus, p.concurrency, int(mix.skew), mix.mem, mix.load,
                    base.waiting, base.delay, int(saturated));
""" + anchor
    for anchor in [*changes, mark, end]:
        if code.count(anchor) != 1:
            raise ValueError(f"Unexpected Gate source at {anchor!r}")
    for old, new in changes.items():
        code = code.replace(old, new)
    return code[:code.index(mark)] + r'''
            // Share the immutable engine and copy each trial's policy, heaps
            // and incumbent. Commit p11 only after recording all other trials.
            auto record = [](int key, const Search &trial) {
                if (!trial.valid(trial.best, trial.optimum)) std::abort();
                std::fprintf(stderr, "GATE %d %lld\n%zu\n", key,
                             (long long)trial.optimum, trial.best.size());
                for (const auto &e : trial.best)
                    std::fprintf(stderr, "%d %d %d %d\n", e.id, e.node, e.start, e.gpu);
            };
            record(-1, *this);
            Plan selected;
            Cost cost = optimum;
            for (int four = 0; four <= 2; ++four) {
                for (int five = 0; five <= 2; ++five) {
                    Search trial = *this;
                    trial.fragmentation(Unlimited, units, four, five);
                    record(10 * four + five, trial);
                    if (four == 1 && five == 1) {
                        selected.swap(trial.best);
                        cost = trial.optimum;
                    }
                }
            }
            best.swap(selected);
            optimum = cost;
            return;
''' + code[code.index(end):]


def validate(case, result):
    # Reattach the actual online replies to each saved suffix. Identical plans
    # share a Python check, but equal costs alone do not imply identical plans.
    stream = BytesIO(result.stderr)
    values, plans = {}, {}
    settings = dict(primary="skip", alternate="skip", cards="", slots="", skew="",
                    memory="", load="", waiting="", delay="", saturated="")
    for name in COLUMNS:
        header = stream.readline()
        while header.startswith(b"SET "):
            assert name == "p11"
            _, alt, four, five, *features = header.decode().split()
            key = ("primary", "alternate")[int(alt)]
            assert settings[key] == "skip" and len(features) == 8
            settings[key] = "p" + four + five
            for field, value in zip(list(settings)[2:], features):
                assert settings[field] in ("", value)
                settings[field] = value
            header = stream.readline()
        label, key, value = header.split()
        assert label == b"GATE" and int(key) == (-1 if name == "prior" else int(name[1:]))
        values[name] = int(value)
        count = stream.readline()
        assert int(count) > 0
        plans[name] = count + b"".join(stream.readline() for _ in range(int(count)))
    assert stream.read() == b"" and result.stdout.endswith(plans["p11"])
    prefix = result.stdout[:-len(plans["p11"])]
    checked = {}
    for name, plan in plans.items():
        if plan not in checked:
            checked[plan] = case.check((prefix + plan).decode("ascii"))["V"]
        assert values[name] == checked[plan] <= values["prior"], name
    return values, settings


def summarize(rows, label):
    for name in COLUMNS:
        if name == "p11":
            continue
        delta = [r["p11"] / r[name] - 1 for r in rows]
        print(label, "p11 vs", name, sum(x < 0 for x in delta), delta.count(0),
              sum(x > 0 for x in delta), format(statistics.mean(delta), "+.5%"))


def run(archive, out, trace):
    with (ROOT / "fgd/results/prior39.csv").open(newline="") as stream:
        weak = {r["tag"] for r in csv.DictReader(stream)
                if r["prior37"] == "1" and float(r["fgd_V"]) > float(r["v2_V"])}
    assert len(weak) == 35
    data = source(archive)
    digest = sha256(data).hexdigest()
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        test = folder / "paired.cpp"
        test.write_text("#include <cstdlib>\n" + instrument(data.decode(), trace))
        exe, _ = prepare("paired", test)["paired"]
        for suite, group, tag, _, case in dataset(folder, "all"):
            encoded = encode(case).encode()
            result = subprocess.run([exe], input=encoded, capture_output=True, check=True, timeout=30)
            values, settings = validate(case, result)
            if trace:
                values.update(settings)
            rows.append(dict(tag=tag, suite=suite, group=group, **values,
                             input_sha256=sha256(encoded).hexdigest(), source_sha256=digest))
    tags = {r["tag"] for r in rows}
    assert len(rows) == len(tags) == 122 and weak <= tags
    with out.open("x", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    summarize(rows, "all122")
    summarize([r for r in rows if r["tag"] in weak], "prior35")


if __name__ == "__main__":
    if not __debug__ or (len(sys.argv) != 3 and not (len(sys.argv) == 4 and sys.argv[3] == "--trace")):
        sys.exit("Use python3 -B paired.py UPLOAD.zip paired.csv [--trace]")
    CACHE.mkdir(exist_ok=True, parents=True)
    with (CACHE / "timing.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        run(Path(sys.argv[1]), Path(sys.argv[2]), len(sys.argv) == 4)
