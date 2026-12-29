"""Recompute paired Gate comparisons, historical losses and time limits from raw CSVs."""
from collections import Counter, defaultdict
import csv
from hashlib import sha256
import os
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
ROOT = Path(os.environ.get("HW40_CONTEST", HERE.parent))
sys.path.insert(0, str(ROOT / "fusion/bench"))
from summarize import collect, compare, write

MODES = ("gate", "fgd", "duo", "v2")
ABLATIONS = ("no-p4", "no-p5", "no-both", "always-p4", "always-p5", "no-rescue")
EXTRA = {"previous": 24, "validation": 30, "new": 30, "oldhold": 30, "holdout": 30}


def read(path):
    with path.open(newline="") as f:
        return list(csv.DictReader(f))


def timing(mode, name, rows):
    worst = max(rows, key=lambda r: float(r["cpu_s"]))
    return dict(mode=mode, suite=name, runs=len(rows), worst=worst["tag"],
                peak_s=worst["cpu_s"], user_s=worst["user_s"], system_s=worst["system_s"],
                peak_kib=max(int(r["rss_kib"]) for r in rows),
                over_one=sum(float(r["cpu_s"]) > 1 for r in rows))


def main(folder):
    history = ROOT / "duo/results"
    inputs = {r["tag"]: r["input_sha256"] for r in read(history / "final.csv")}
    assert len(inputs) == 122
    # Freeze membership using only the earlier FGD study, before reading Gate scores.
    past = ROOT / "fgd/results"
    weak = {r["tag"]: r for r in read(past / "prior39.csv")
            if int(r["prior37"]) == 1 and float(r["fgd_V"]) > float(r["v2_V"])}
    assert len(weak) == 35 and weak.keys() <= inputs.keys()
    digest = sha256((HERE / "Solution.cpp").read_bytes().replace(b"\r\n", b"\n")).hexdigest()
    sources = {m: digest for m in ("gate", *ABLATIONS)}
    for m in MODES[1:]:
        sources[m], = {r["source_sha256"] for r in read(past / (m + ".csv"))}

    cpu, comparisons, cohorts, details = [], [], [], []
    timed = defaultdict(list)
    idle_hashes = set()

    def path(name):
        return folder / (name + ".csv")

    def check(name, modes, size, repeats=1, first=1):
        rows = read(path(name))
        assert {r["mode"] for r in rows} == set(modes), name
        assert {int(r["trial"]) for r in rows} == set(range(first, first + repeats)), name
        for r in rows:
            assert not r.get("error") and int(r["V"]) == sum(int(r[k]) for k in "DCF"), (name, r)
            assert r.get("source_sha256", r.get("source", sources[r["mode"]])) == sources[r["mode"]], name
            if "input_sha256" in r and name.removesuffix("-gate5") not in EXTRA:
                assert inputs[r["tag"]] == r["input_sha256"], name
        assert len({r["tag"] for r in rows}) == size, name
        assert len({(r["mode"], r["tag"], r["trial"]) for r in rows}) == len(rows), name
        for m in modes:
            group = [r for r in rows if r["mode"] == m]
            count = Counter(r["tag"] for r in group)
            assert len(count) == size and set(count.values()) == {repeats}, (name, m)
            if name.removesuffix("-gate5") in ("idle", "pin"):
                idle_hashes.update(r["sha256"] for r in group)
            elif m in (*MODES, "gate5"):
                timed[m].extend(group)
            label = ("weak-ablation" if name.startswith("weak-") else "ablation") if m in ABLATIONS else name
            cpu.append(timing(m, label, group))
        return rows

    def paired(table, groups, dest, refs=MODES[1:]):
        cases = {label: [table["gate"][k] for k in sorted(tags)] for label, tags in groups.items()}
        for m in refs:
            dest.extend(compare(cases, "gate", table[m]))

    for m in MODES:
        check(m, [m], 122)
        check(m + "-repeat", [m], 12, 2, first=2)
        check("hot-" + m, [m], 13, 3)
        rows = check("weak-" + m, [m], 35, 3)
        assert {r["tag"] for r in rows} == weak.keys(), m
    base = collect([path(m + ext) for m in MODES for ext in ("", "-repeat")])
    hot = collect([path("hot-" + m) for m in MODES])
    repeat = collect([path("weak-" + m) for m in MODES])
    paired(base, {"final": inputs}, comparisons)
    paired(hot, {"hot": hot["gate"]}, comparisons)
    paired(repeat, {"weak": weak}, comparisons)
    batch = {k for k in inputs if not base["gate"][k]["last"]}
    groups = {"weak35-batch": weak.keys() & batch, "weak35-online": weak.keys() - batch}
    paired(base, {"weak35": weak, "other87": inputs.keys() - weak.keys(),
                  "batch": batch, "online": inputs.keys() - batch, **groups}, cohorts)
    paired(repeat, {"repeat-" + label: tags for label, tags in groups.items()}, cohorts)
    for k, old in weak.items():
        row = dict(tag=k, last=base["gate"][k]["last"],
                   previous_gap=float(old["v2_score"]) - float(old["fgd_score"]))
        # The extra three trials are a separate paired study, never pooled with the main set.
        for prefix, table in (("", base), ("repeat_", repeat)):
            for m in MODES:
                for key in ("V", "D", "C", "F", "score"):
                    row[prefix + m + "_" + key] = table[m][k][key]
            score = table["gate"][k]["score"]
            row[prefix + "new_gap"] = table["v2"][k]["score"] - score
            row[prefix + "gain_over_fgd"] = score - table["fgd"][k]["score"]
        details.append(row)

    seen = set(inputs.values())
    for name, size in EXTRA.items():
        rows = check(name, MODES, size)
        hashes = {r["input_sha256"] for r in rows}
        assert len(hashes) == size and not hashes.intersection(seen), name
        seen.update(hashes)
        table = collect([path(name)])
        paired(table, {name: table["gate"]}, comparisons)
        if name == "holdout":
            targets = {r["tag"] for r in rows if r["split"] == "targeted"}
            assert len(targets) == 18
            paired(table, {"holdout-targeted": targets,
                           "holdout-general": set(table["gate"]) - targets}, cohorts)

    # Each ablation is run once. Use trial one for both controls, never a median of three.
    for m in ABLATIONS:
        check(m, [m], 122)
    single = collect([path(m) for m in ("gate", *ABLATIONS)])
    paired(single, {"ablation": inputs}, comparisons, refs=ABLATIONS)
    for m in ABLATIONS:
        rows = check("weak-" + m, [m], 35, 3)
        assert {r["tag"] for r in rows} == weak.keys()
    weak_ablation = collect([path("weak-" + m) for m in ("gate", *ABLATIONS)])
    paired(weak_ablation, {"weak-ablation": weak}, comparisons, refs=ABLATIONS)
    check("edge", MODES, 33)
    check("stress", MODES, 7, 3)
    check("idle", MODES, 1)
    check("pin", ["gate"], 1, 3)
    assert len(idle_hashes) == 1 and all(idle_hashes)
    # A fresh, directly compiled ZIP of the best P5 ablation. Do not pool
    # these runs with the earlier -D flag trials used to select the finalist.
    source = (HERE / "Solution.cpp").read_bytes().replace(b"\r\n", b"\n")
    assert source.count(b"#define GATE_FIVE 1\n") == 1
    sources["gate5"] = sha256(source.replace(b"#define GATE_FIVE 1\n", b"#define GATE_FIVE 2\n")).hexdigest()
    check("gate5", ["gate5"], 122)
    check("gate5-repeat", ["gate5"], 12, 2, first=2)
    check("hot-gate5", ["gate5"], 13, 3)
    check("weak-gate5", ["gate5"], 35, 3)
    check("edge-gate5", ["gate5"], 33)
    check("stress-gate5", ["gate5"], 7, 3)
    check("idle-gate5", ["gate5"], 1)
    check("pin-gate5", ["gate5"], 1, 3)
    assert len(idle_hashes) == 1
    finalist, flips = [], []

    def compare_finalist(table, name, tags=None):
        items = table["gate5"]
        if tags is None:
            tags = items.keys()
        for m in MODES:
            assert table[m].keys() == items.keys()
            finalist.extend(compare({name: [items[k] for k in sorted(tags)]}, "gate5", table[m]))

    all_modes = ("gate5", *MODES)
    major = collect([path(m + ext) for m in all_modes for ext in ("", "-repeat")])
    fresh = collect([path("weak-" + m) for m in all_modes])
    compare_finalist(major, "final")
    compare_finalist(major, "weak35", weak)
    compare_finalist(fresh, "weak")
    compare_finalist(fresh, "weak-batch", weak.keys() & batch)
    compare_finalist(fresh, "weak-online", weak.keys() - batch)
    compare_finalist(collect([path("hot-" + m) for m in all_modes]), "hot")
    for name, size in EXTRA.items():
        check(name + "-gate5", ["gate5"], size)
        compare_finalist(collect([path(name), path(name + "-gate5")]), name)
    for tag in sorted(weak):
        row = dict(tag=tag, last=fresh["gate5"][tag]["last"])
        for table, prefix in ((major, ""), (fresh, "repeat_")):
            for m in all_modes:
                for field in ("V", "D", "C", "F", "score"):
                    row[prefix + m + "_" + field] = table[m][tag][field]
        flips.append(row)
    write(path("gate5-weak35"), flips)
    write(path("gate5-comparisons"), finalist)
    for m in all_modes:
        assert len(timed[m]) == 488
        cpu.append(timing(m, "excluding-idle", timed[m]))
    # Diagnostics share one prefix within each row. Repeating an instrumented
    # executable can still change CPU cutoffs before that prefix is established.
    diagnostics = []
    for name in ("paired", "activation", "stages"):
        rows = read(path(name))
        assert len(rows) == len(inputs) and {r["tag"] for r in rows} == inputs.keys()
        for r in rows:
            assert r["input_sha256"] == inputs[r["tag"]] and r["source_sha256"] == digest
            if name == "stages":
                before, after, prior, final = (int(r[k]) for k in
                                               ("gate_before", "gate_after", "pre_rescue", "final"))
                assert before >= after >= prior >= final
                assert before - after == int(r["gate_gain"]) and prior - final == int(r["rescue_gain"])
            else:
                assert all(0 < int(r[f"p{i}{j}"]) <= int(r["prior"]) for i in range(3) for j in range(3))
        groups = {"all": rows, "weak35": [r for r in rows if r["tag"] in weak]}
        if name == "activation":
            for r in rows:
                if r["primary"] == "skip":
                    assert r["alternate"] == "skip"
                    groups.setdefault("skip", []).append(r)
                    continue
                keys = ("primary-" + r["primary"], "alternate-" + r["alternate"],
                        "p4-first-" + r["primary"][1], "p5-first-" + r["primary"][2],
                        "cards-" + ("2" if r["cards"] == "2" else "other"),
                        "saturated-" + r["saturated"], "skew-" + r["skew"])
                for key in keys:
                    groups.setdefault(key, []).append(r)
        metrics = [("p11", k) for k in ("prior", "p00", "p01", "p02", "p10", "p12", "p20", "p21", "p22")]
        if name == "stages":
            metrics = [("gate_after", "gate_before"), ("final", "pre_rescue")]
        for label, samples in groups.items():
            for target, ref in metrics:
                delta = [int(r[target]) / int(r[ref]) - 1 for r in samples]
                diagnostics.append(dict(source=name, group=label, target=target, reference=ref,
                                        cases=len(delta), wins=sum(x < 0 for x in delta), ties=delta.count(0),
                                        losses=sum(x > 0 for x in delta), mean_change=sum(delta) / len(delta)))
    write(path("conditions"), diagnostics)
    write(path("weak35"), sorted(details, key=lambda r: -r["previous_gap"]))
    write(path("cohorts"), cohorts)
    write(path("cpu"), cpu)
    write(path("comparisons"), comparisons)


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        sys.exit("Use python3 -B report.py OUTPUT_DIR with assertions enabled")
    main(Path(sys.argv[1]))
