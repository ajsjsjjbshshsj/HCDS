"""Paired diagnostics. Stop at the FGD step and replay six masks from a common prefix.
Trial counts are bounded by problem size, with no timing cutoff on the diagnostic step.
This build is not an entry and is never used to measure CPU compliance.
"""
import csv
import fcntl
from hashlib import sha256
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "fusion/bench"))
from native import CACHE, prepare, source
from workloads import dataset, encode

COLUMNS = ["prior", "fgd"] + [f"no_p{n}" for n in range(1, 6)]


def instrument(code):
    old = "void fragmentation(double until, int units) {"
    mark = "            if (Fgd::enabled) {"
    end = "            for (int k = 1; k <= std::min(base.waiting, 35)"
    for segment in [old, mark, end, "sim.fgd.mask = Fgd::enabled;"]:
        assert code.count(segment) == 1
    code = code.replace(old, old.replace("units)", "units, unsigned mask)"))
    code = code.replace("sim.fgd.mask = Fgd::enabled;", "sim.fgd.mask = mask;")
    return code[:code.index(mark)] + r'''
            std::fprintf(stderr, "MASKS %lld", (long long)optimum);
            for (int bit = 0; bit < 5; ++bit) {
                Search control = *this;
                control.fragmentation(Unlimited, units, Fgd::enabled & ~(1u << bit));
                if (!control.valid(control.best, control.optimum)) std::abort();
                std::fprintf(stderr, " %lld", (long long)control.optimum);
            }
            fragmentation(Unlimited, units, Fgd::enabled);
            std::fprintf(stderr, " %lld\n", (long long)optimum);
            return;
''' + code[code.index(end):]


def run(archive, out):
    data = source(archive)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        test = folder / "ablation.cpp"
        test.write_text("#include <cstdlib>\n" + instrument(data.decode()))
        exe, _ = prepare("paired", test)["paired"]
        rows = []
        for suite, group, tag, _, case in dataset(folder, "all"):
            encoded = encode(case).encode()
            result = subprocess.run([exe], input=encoded, capture_output=True, check=True, timeout=30)
            checked = case.check(result.stdout.decode())
            words = result.stderr.decode().split()
            assert words[0] == "MASKS" and len(words) == 8
            values = [int(words[1]), int(words[-1]), *map(int, words[2:-1])]
            assert values[1] == checked["V"] and max(values) == values[0]
            rows.append(dict(tag=tag, suite=suite, group=group, **dict(zip(COLUMNS, values)),
                             input_sha256=sha256(encoded).hexdigest(), source_sha256=sha256(data).hexdigest()))
        assert len(rows) == 122
        with out.open("x", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
        for name in COLUMNS:
            delta = [r["fgd"] / r[name] - 1 for r in rows]
            print(name, sum(x < 0 for x in delta), delta.count(0), sum(x > 0 for x in delta),
                  format(statistics.mean(delta), "+.5%"))


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        sys.exit("Use python3 -B paired.py UPLOAD.zip paired.csv")
    CACHE.mkdir(exist_ok=True, parents=True)
    with (CACHE / "timing.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        run(Path(sys.argv[1]), Path(sys.argv[2]))
