"""Measure the frozen prior losses, fresh groups and CPU separately."""
from collections import defaultdict
from pathlib import Path
import csv
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "fusion/bench"))
from summarize import collect, compare, write


def read(path):
    with path.open(newline="") as source:
        return list(csv.DictReader(source))


def by_tag(path):
    result = defaultdict(dict)
    for r in read(path):
        result[r["tag"]][r["mode"]] = r
    return result


def main(folder):
    # Lock membership to the previous experiment, before any Nova runs.
    previous = root / "duo/results"
    old = by_tag(previous / "final-medians.csv")
    delta = {k: float(x["v2"]["score"]) - float(x["duo"]["score"]) for k, x in old.items()}
    losses = sorted((k for k in delta if delta[k] > 0.), key=delta.get, reverse=True)
    assert len(losses) == 39
    signatures = {r["tag"]: r["input_sha256"] for r in read(previous / "final.csv")}
    assert signatures == {r["tag"]: r["input_sha256"] for r in read(folder / "nova.csv")}
    modes = ("nova", "duo", "v2")
    runs = [folder / (m + ext) for m in modes for ext in (".csv", "-repeat.csv")]
    base = collect(runs)
    assert all(len(base[m]) == 122 for m in modes)
    details = []
    for k in losses:
        row = dict(tag=k, previous_gap=delta[k])
        for m in modes:
            for key in ("V", "D", "C", "F", "score"):
                row[m + "_" + key] = base[m][k][key]
        row["new_gap"] = row["v2_score"] - row["nova_score"]
        row["gain_over_duo"] = row["nova_score"] - row["duo_score"]
        details.append(row)
    write(folder / "prior39.csv", details)
    fresh = collect([folder / "fresh.csv"])
    assert len(fresh["nova"]) == 30
    fresh_targets = {r["tag"] for r in read(folder / "fresh.csv") if r["split"] == "targeted"}
    assert len(fresh_targets) == 18
    cohorts = []
    for table, parts in (
        (base, {"prior39": losses, "other83": set(old) - set(losses),
                "repeat-loss": [k for k in old if base["duo"][k]["V"] > base["v2"][k]["V"]]}),
        (fresh, {"fresh-targeted": fresh_targets, "fresh-general": set(fresh["nova"]) - fresh_targets}),
    ):
        subset = {key: [table["nova"][k] for k in sorted(tags)] for key, tags in parts.items()}
        for m in ("duo", "v2"):
            cohorts.extend(compare(subset, "nova", table[m]))
    write(folder / "cohorts.csv", cohorts)

    cpu = []
    for m in modes:
        rows = []
        for name in (m, m + "-repeat", "fresh", "unseen", "hot-" + m, "edge", "stress", "idle", "pin"):
            group = [r for r in read(folder / (name + ".csv")) if r["mode"] == m]
            if not group:
                assert name == "pin" and m != "nova"
                continue
            if name not in ("idle", "pin"):
                rows.extend(group)
            cpu.append(timing(m, name, group))
        cpu.append(timing(m, "excluding-idle", rows))
    write(folder / "cpu.csv", cpu)


def timing(mode, name, rows):
    assert all(not r.get("error") and r["V"] for r in rows)
    worst = max(rows, key=lambda r: float(r["cpu_s"]))
    return dict(mode=mode, suite=name, runs=len(rows), worst=worst["tag"],
                peak_s=worst["cpu_s"], user_s=worst["user_s"], system_s=worst["system_s"],
                peak_kib=max(int(r["rss_kib"]) for r in rows),
                over_one=sum(float(r["cpu_s"]) > 1 for r in rows))


if __name__ == "__main__":
    main(Path(sys.argv[1]))
