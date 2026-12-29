"""Recompute paired FGD comparisons, historical losses and time limits from raw CSVs."""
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

MODES = ("fgd", "duo", "v2")
ABLATIONS = ("no-p1", "no-p2", "no-p3", "no-p4", "no-p5", "off")
EXTRA = {"previous": 24, "validation": 30, "new": 30, "holdout": 30}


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
    old = defaultdict(dict)
    for r in read(history / "final-medians.csv"):
        old[r["tag"]][r["mode"]] = r
    # Freeze membership on historical Duo. All actual comparisons use this run.
    losses = [k for k, x in old.items() if float(x["duo"]["V"]) > float(x["v2"]["V"])]
    assert len(losses) == 39
    digest = sha256((HERE / "Solution.cpp").read_bytes().replace(b"\r\n", b"\n")).hexdigest()
    sources = {m: digest for m in ("fgd", *ABLATIONS)}
    for mode, file in (("duo", "final"), ("v2", "ref-v2")):
        sources[mode], = {r["source_sha256"] for r in read(history / (file + ".csv"))}

    cpu, comparisons, cohorts, details = [], [], [], []
    timed = defaultdict(list)
    idle_hashes = set()

    def path(name):
        return folder / (name + ".csv")

    def check(name, modes, size, repeats=1):
        rows = read(path(name))
        assert {r["mode"] for r in rows} == set(modes), name
        for r in rows:
            assert not r.get("error") and int(r["V"]) == sum(int(r[k]) for k in "DCF"), (name, r)
            assert r.get("source_sha256", r.get("source", sources[r["mode"]])) == sources[r["mode"]], name
            if "input_sha256" in r and name not in EXTRA:
                assert inputs[r["tag"]] == r["input_sha256"], name
        assert len({r["tag"] for r in rows}) == size, name
        assert len({(r["mode"], r["tag"], r["trial"]) for r in rows}) == len(rows), name
        for m in modes:
            group = [r for r in rows if r["mode"] == m]
            count = Counter(r["tag"] for r in group)
            assert len(count) == size and set(count.values()) == {repeats}, (name, m)
            if name in ("idle", "pin"):
                idle_hashes.update(r["sha256"] for r in group)
            elif m in MODES:
                timed[m].extend(group)
            cpu.append(timing(m, "ablation" if m in ABLATIONS else name, group))
        return rows

    def paired(table, groups, dest, candidate="fgd", refs=("duo", "v2")):
        cases = {label: [table[candidate][k] for k in sorted(tags)] for label, tags in groups.items()}
        for m in refs:
            dest.extend(compare(cases, candidate, table[m]))

    for m in MODES:
        check(m, [m], 122)
        check(m + "-repeat", [m], 12, 2)
        check("hot-" + m, [m], 13, 3)
    base = collect([path(m + ext) for m in MODES for ext in ("", "-repeat")])
    hot = collect([path("hot-" + m) for m in MODES])
    paired(base, {"final": inputs}, comparisons)
    paired(hot, {"hot": hot["fgd"]}, comparisons)
    current = [k for k in inputs if base["duo"][k]["V"] > base["v2"][k]["V"]]
    # On c23c6eb, Duo was rerun alongside Duo Plus. Among the 39 historical
    # losses, only these two were no longer losses for the unchanged Duo.
    recurring = set(losses) - {"extra-06", "train-hot-1"}
    assert len(recurring) == 37
    batch = {k for k in inputs if not int(base["fgd"][k]["last"])}
    paired(base, {"prior39": losses, "prior37": recurring,
                  "batch": batch, "online": set(inputs) - batch,
                  "other83": set(inputs) - set(losses),
                  "current-duo-loss": current}, cohorts)
    for k in losses:
        row = dict(tag=k, prior37=int(k in recurring), previous_gap=float(old[k]["v2"]["score"]) - float(old[k]["duo"]["score"]))
        for m in MODES:
            for key in ("V", "D", "C", "F", "score"):
                row[m + "_" + key] = base[m][k][key]
        row["new_gap"] = row["v2_score"] - row["fgd_score"]
        row["gain_over_duo"] = row["fgd_score"] - row["duo_score"]
        details.append(row)

    seen = set(inputs.values())
    for name, size in EXTRA.items():
        rows = check(name, MODES, size)
        hashes = {r["input_sha256"] for r in rows}
        assert len(hashes) == size and not hashes.intersection(seen), name
        seen.update(hashes)
        table = collect([path(name)])
        paired(table, {name: table["fgd"]}, comparisons)
        if name == "holdout":
            targets = {r["tag"] for r in rows if r["split"] == "targeted"}
            assert len(targets) == 18
            paired(table, {"holdout-targeted": targets,
                           "holdout-general": set(table["fgd"]) - targets}, cohorts)

    # Each ablation is run once. Use trial one for both controls, never a median of three.
    for m in ABLATIONS:
        check(m, [m], 122)
    single = collect([path(m) for m in ("fgd", "duo", *ABLATIONS)])
    paired(single, {"ablation": inputs}, comparisons, refs=ABLATIONS)
    paired(single, {"clock-control": inputs}, comparisons, candidate="off", refs=["duo"])
    check("edge", MODES, 33)
    check("stress", MODES, 7, 3)
    check("idle", MODES, 1)
    check("pin", ["fgd"], 1, 3)
    assert len(idle_hashes) == 1 and all(idle_hashes)
    for m in MODES:
        assert len(timed[m]) == 353
        cpu.append(timing(m, "excluding-idle", timed[m]))
    # Both diagnostics use a special binary. Neither contributes CPU samples.
    for name in ("paired", "stages"):
        records = read(path(name))
        assert len(records) == 122 and {r["tag"] for r in records} == set(inputs), name
        for row in records:
            assert row["source_sha256"] == digest and row["input_sha256"] == inputs[row["tag"]]
            if name == "paired":
                for key in ("fgd", "no_p1", "no_p2", "no_p3", "no_p4", "no_p5"):
                    assert int(row[key]) <= int(row["prior"])
            else:
                assert int(row["before"]) >= int(row["after"]) >= int(row["final"])
    write(path("prior39"), sorted(details, key=lambda r: -r["previous_gap"]))
    write(path("cohorts"), cohorts)
    write(path("cpu"), cpu)
    write(path("comparisons"), comparisons)


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 2:
        sys.exit("Use python3 -B report.py OUTPUT_DIR with assertions enabled")
    main(Path(sys.argv[1]))
