"""Rebuild Step 7 evidence from immutable raw runs. No scheduling or retiming."""
import argparse
from collections import Counter, defaultdict
import csv
import hashlib
import io
import json
from math import isclose
from pathlib import Path
from statistics import median, quantiles


HERE = Path(__file__).resolve().parent
STEP6 = HERE / "step6"
RAW = STEP6 / "holdout"
LEVELS = ("ordered", "lower", "capacity", "slot")
JOINT = ("x_only", "j_only", "planned", "no_slots")
PROBES = ("C_p3_heavy_bare_3", "C_p3_heavy_tail_3")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read(name, root=RAW):
    with (root / (name + ".csv")).open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def index(rows, *fields):
    result = {}
    for row in rows:
        key = tuple(row[field] for field in fields)
        require(key not in result, f"duplicate row {key}")
        result[key] = row
    return result


def partitions():
    data = (STEP6 / "manifest.csv").read_bytes().replace(b"\r\n", b"\n")
    frozen = json.loads((STEP6 / "frozen.json").read_text(encoding="utf-8"))
    require(hashlib.sha256(data).hexdigest() == frozen["examples/step6/manifest.csv"],
            "manifest mismatch")
    holdout = [r for r in read("manifest", STEP6) if r["split"] == "holdout"]
    require(len(holdout) == len({r["sha256"] for r in holdout}) == 880
            and not any(r["duplicate_of"] for r in holdout), "holdout contamination")
    families = {f: sorted(r["case"] for r in holdout if r["family"] == f) for f in "ABC"}
    require(list(map(len, families.values())) == [480, 320, 80], "family counts")
    families["primary"] = families["A"] + families["B"]
    return families, {r["case"]: int(r["tasks"]) for r in holdout}


def paired(cases, values, base, mode):
    a = [values[c, base] for c in cases]
    b = [values[c, mode] for c in cases]
    ratios = [x / y for x, y in zip(a, b)]
    delta = [x - y for x, y in zip(a, b)]
    q1, mid, q3 = quantiles(ratios, method="inclusive")
    return dict(baseline=base, mode=mode, n=len(a), better=sum(d > 0 for d in delta),
                equal=delta.count(0), worse=sum(d < 0 for d in delta),
                base_median=median(a), mode_median=median(b), q1=q1, median_ratio=mid,
                q3=q3, median_delta=median(delta), worst_delta=min(delta),
                worst_delta_case=cases[delta.index(min(delta))], total_delta=sum(delta))


def timings(name):
    rows = index(read(name), "case", "mode")
    result = {}
    for key, row in rows.items():
        samples = [int(row[f"t{i}_ns"]) for i in range(1, 6)]
        require(min(samples) >= 0, f"negative sample {key}")
        value = median(samples)
        require(value == int(row["median_ns"]) and value > 0, f"median {key}")
        if key[1] in ("full", *LEVELS):
            result[key] = value
    return result


def pruning(groups, runs):
    counts = index(read("pruning"), "case", "mode")
    links = index(read("links"), "case", "mode")
    fields = "planned_s makespan_s compute_s service_s wait_s utilization peak first_diff".split()
    for (case, mode), row in counts.items():
        full, level = runs[case, "full"], runs[case, mode]
        why = f"pruning {case} {mode}"
        require(all(full[k] == level[k] for k in fields)
                and links[case, mode]["busy_seconds"] == links[case, "full"]["busy_seconds"], why)
        skipped = int(row["feasible"]) - int(row["trials"])
        require(row["feasible"] == full["trials"] and row["trials"] == level["trials"]
                and skipped == sum(int(row[k]) for k in LEVELS[1:])
                and (float(row["min_loss_s"] or 0) > 0) == (skipped > 0), why)
        # Higher levels must account for exactly the new exclusions.
        i = LEVELS.index(mode)
        previous = runs[case, LEVELS[i - 1]] if i else full
        require(int(previous["trials"]) - int(level["trials"]) ==
                (int(row[mode]) if i else 0), why)
    costs = {"msvc": timings("timings"), "gcc": timings("timings_gcc")}
    totals, elapsed = [], []
    for group, cases in groups.items():
        for prev, mode in zip(("full", *LEVELS), LEVELS):
            rows = [counts[c, mode] for c in cases]
            sums = {k: sum(int(r[k]) for r in rows)
                    for k in ("feasible", "trials", *LEVELS[1:], "zero", "numeric")}
            totals.append(dict(group=group, mode=mode, n=len(cases), **sums,
                               reduction=1 - sums["trials"] / sums["feasible"],
                               new_cut_cases=sum(int(r.get(mode, 0)) > 0 for r in rows),
                               min_loss_s=min((float(r["min_loss_s"]) for r in rows
                                               if r["min_loss_s"]), default="")))
            for platform, values in costs.items():
                for base in dict.fromkeys(("full", prev)):
                    elapsed.append(dict(group=group, platform=platform,
                                        **paired(cases, values, base, mode)))
    return totals, elapsed


def prefix_scores(row):
    def f(key):
        return float(row[key])

    keep = max(f("keep_x"), f("keep_j"), f("other"))
    local = max(f("local_x"), f("local_j"), f("other"))
    votes = dict(joint=local < keep, x_only=f("local_x") < f("keep_x"),
                 j_only=f("local_j") < f("keep_j"),
                 planned=local < max(f("planned_x"), f("planned_j"), f("other")),
                 no_slots=max(f("free_local_x"), f("free_local_j"), f("other"))
                 < max(f("free_x"), f("free_j"), f("other")))
    require(keep == f("keep_q") and local == f("local_q")
            and all(int(row[k]) == v for k, v in votes.items()), f"prefix {row['case']}")
    return keep, local


def direction(a, b):
    return "better" if b < a else "worse" if b > a else "equal"


def slots(tasks, selected, processors):
    """Reconstruct the serialized slot order from task intervals, excluding the suffix."""
    result = [""] * processors
    for t in sorted(selected, key=lambda k: float(tasks[k]["planned_start"])):
        result[int(tasks[t]["resource"])] += f"{t} "
    return "".join(f"[{group}]" for group in result)


def intervention(row, runs, traces, manifest):
    """All comparable C probes have one decision. Full keeps X and J-only moves X."""
    case = row["case"]
    why = f"intervention {case}"
    step, x, j = (int(row[k]) for k in ("step", "x", "j"))
    count, processors = int(manifest["tasks"]), int(manifest["processors"])
    tail = manifest["shape"].endswith("_tail")
    y = x + 1
    # In probe(), Y is an optional independent task appended after X in task ID order.
    require(manifest["family"] == "C" and j == x - 1 and count == y + tail
            and x <= step < count and row["j_only"] == "1" and row["x_only"] == "0", why)
    prefix = set(range(x)) | ({y} if step > x else set())
    keep, local = traces[case, "full"], traces[case, "j_only"]
    require(set(keep) == set(local) == set(range(count))
            and {t for t in keep if keep[t]["resource"] != local[t]["resource"]} == {x}
            and keep[x]["resource"] == row["default_p"] and local[x]["resource"] == row["local_p"], why)
    require(slots(keep, prefix, processors) == slots(local, prefix, processors) == row["prefix"]
            and slots(keep, prefix | {x}, processors) == row["keep_slots"]
            and slots(local, prefix | {x}, processors) == row["local_slots"], why)
    for name, task in (("rf", "a"), ("re", "b")):
        require(float(row[name]) == float(keep[int(row[task])]["end"]), why)
    require(float(row["other"]) == max(float(keep[t]["planned_end"]) for t in prefix - {j}), why)
    errors = {}
    for side, mode, tasks in (("keep", "full", keep), ("local", "j_only", local)):
        require(float(row[side + "_s"]) == float(runs[case, mode]["makespan_s"])
                == max(float(t["end"]) for t in tasks.values()), why)
        for label, task in (("x", x), ("j", j)):
            actual = float(tasks[task]["end"])
            error = float(row[f"{side}_{label}"]) - actual
            require(actual == float(row[f"{side}_end_{label}"]) and error == 0, why)
            errors[f"{side}_{label}_error_s"] = error
    moved = int(row["joint"])
    a, b = float(row["keep_s"]), float(row["local_s"])
    require(float(runs[case, "joint"]["makespan_s"]) == (b if moved else a), why)
    if moved:
        require(traces[case, "joint"] == local, why)
    loss = moved and b > a
    if loss:
        require(tail and y not in prefix and local[y]["resource"] == local[x]["resource"]
                and float(local[y]["ready"]) == 0
                and float(local[y]["start"]) == float(local[x]["end"])
                and float(local[y]["end"]) == b
                and max(float(local[t]["end"]) for t in range(y)) < a, why)
    return dict(case=case, step=step, x=x, j=j, has_tail=int(tail), tail_in_prefix=int(y in prefix),
                moved=moved, keep_q_s=float(row["keep_q"]), local_q_s=float(row["local_q"]),
                keep_s=a, local_s=b, local_gain_s=a - b, joint_gain_s=a - b if moved else 0.0,
                **errors, keep_tail_end_s=keep[y]["end"] if tail else "",
                local_tail_end_s=local[y]["end"] if tail else "", tail_decisive_loss=int(loss))


def interventions(pairs, runs, events):
    manifest = index(read("manifest", STEP6), "case")
    traces = defaultdict(dict)
    for row in events:
        if row["type"] == "task":
            tasks = traces[row["case"], row["mode"]]
            t = int(row["task"])
            require(t not in tasks, f"duplicate task {row['case']} {t}")
            tasks[t] = {k: v for k, v in row.items() if k != "mode"}
    return [intervention(row, runs, traces, manifest[key]) for key, row in pairs.items()]


def decisions(groups, tasks, pairs, runs):
    controls = index(read("controls"), "case", "mode")
    diagnostics = index(read("diagnostics"), "case")
    spans = {key: float(r["makespan_s"]) for key, r in runs.items()}
    for (case, mode), row in controls.items():
        require(sum(int(v) for k, v in row.items() if k not in
                    ("case", "mode", "projections", "triggered", "compared", "moved"))
                == tasks[case] and row["moved"] == row["accepted"], f"counts {case} {mode}")
        if mode == "fixed":
            require(int(row["compared"]) == int((case,) in pairs), f"coverage {case}")
    placement, prefixes, contrasts, quality = [], [], [], []
    for group, cases in groups.items():
        for mode in ("fcfs", "heft", "cpop", "no_queue", "topo", "full", "joint", "slot", "strict"):
            metrics = {k: median(float(runs[c, mode][k]) for c in cases)
                       for k in ("compute_s", "service_s", "wait_s", "utilization", "peak")}
            quality.append(dict(group=group, **paired(cases, spans, "heft", mode), **metrics))
        for mode in ("joint", *JOINT, "fixed", "shared"):
            rows = [controls[c, mode] for c in cases]
            totals = {k: sum(int(r[k]) for r in rows) for k in list(rows[0])[2:]}
            placement.append(dict(group=group, mode=mode, n=len(cases),
                                  tasks=sum(tasks[c] for c in cases), **totals))
        rows = [pairs[c,] for c in cases if (c,) in pairs]
        counts = Counter()
        for row in rows:
            keep, local = prefix_scores(row)
            counts[direction(keep, local), direction(float(row["keep_s"]), float(row["local_s"]))] += 1
        signs = ("better", "equal", "worse")
        matrix = {f"{i}_{j}": counts[i, j] for i in signs for j in signs}
        diffs = {"diff_" + k: sum(r[k] != r["joint"] for r in rows) for k in JOINT}
        def present(key):
            return sum(int(diagnostics[c,][key]) > 0 for c in cases)
        prefixes.append(dict(group=group, n=len(cases), comparable=len(rows),
                             reversed_cases=present("reversed_links"),
                             exposed_cases=present("exposed_join_inputs"),
                             chain_cases=present("finish_chain_inputs"),
                             independent_diff=sum(bool(diagnostics[c,]["first_joint_vs_x"])
                                                  for c in cases), **diffs, **matrix))
        for base in ("full", *JOINT, "shared"):
            contrasts.append(dict(group=group, **paired(cases, spans, base, "joint")))
    return placement, prefixes, contrasts, quality


def trace(case, mode, events, pair, run):
    """Validate the two seed-3 probes, using their known edges and fixed slot order."""
    local = mode == "joint"
    tail = case == PROBES[1]
    why = f"timeline {case} {mode}"
    require([int(pair[k]) for k in ("a", "b", "x", "j", "link", "joint")] == [1, 2, 6, 5, 0, 1], why)
    tasks = {int(r["task"]): r for r in events if r["type"] == "task"}
    hops = {int(r["task"]): r for r in events if r["type"] == "hop"}
    # Graph from step6_cases.h::probe. Tasks 3 and 4 are at the same endpoint as J.
    work = [13, 11, 8, 80, 80, 149, 70] + ([24] if tail else [])
    cpus = [0, 0, 0, 1, 2, 1, 0 if local else 2] + ([0] if tail else [])
    require(set(tasks) == set(range(len(work))) and set(hops) == ({5} if local else {5, 6})
            and len(events) == len(work) + len(hops), why)
    for t, row in tasks.items():
        require(int(row["resource"]) == cpus[t] and row["source"] == row["hop"] == "", why)
    for t, row in hops.items():
        require(int(row["source"]) == (2 if t == 5 else 1) and row["hop"] == row["resource"] == "0", why)
    for planned in (True, False):
        start, end = ("planned_start", "planned_end") if planned else ("start", "end")
        free = defaultdict(float)
        done = {}
        for t, cpu in enumerate(cpus):
            if t in (0, 3, 4, 7):
                ready = 0
            elif t in (1, 2):
                ready = done[t - 1]
            elif t == 5:
                ready = max(done[3], done[4], float(hops[5][end]))
            else:
                ready = done[1] if local else float(hops[6][end])
            begin = max(ready, free[cpu])
            done[t] = free[cpu] = begin + work[t] / (1 if cpu == 0 else 4)
            require(float(tasks[t][start]) == begin and float(tasks[t][end]) == done[t]
                    and (planned or float(tasks[t]["ready"]) == ready), why)
        link_free = 0
        for t in ([5] if local else [5, 6] if planned else [6, 5]):
            ready = done[int(hops[t]["source"])]
            begin = max(ready, link_free)
            link_free = begin + (11 if t == 5 else 34)
            require(float(hops[t][start]) == begin and float(hops[t][end]) == link_free
                    and (planned or float(hops[t]["ready"]) == ready), why)
            if not local:
                key = ("plan_" if planned else "corrected_") + ("e" if t == 5 else "f")
                require(list(map(float, pair[key].split("|"))) == [begin, link_free], why)
        require(max(done.values()) == float(run["planned_s" if planned else "makespan_s"]), why)
    side = "local" if local else "keep"
    require(sum(float(r["end"]) - float(r["start"]) for r in tasks.values()) == float(run["compute_s"])
            and sum(float(r["end"]) - float(r["start"]) for r in hops.values()) == float(run["service_s"])
            and sum(float(r["start"]) - float(r["ready"]) for r in hops.values()) == float(run["wait_s"]), why)
    require(float(pair[side + "_end_x"]) == done[6] and float(pair[side + "_end_j"]) == done[5]
            and float(pair[side + "_s"]) == max(done.values())
            and int(pair["local_p" if local else "default_p"]) == cpus[6], why)
    return dict(case=case, mode=mode, q_s=float(pair[side + "_q"]), x_processor=cpus[6],
                x_end_s=done[6], j_end_s=done[5], tail_end_s=done.get(7, ""),
                makespan_s=max(done.values()), last_task=max(done, key=done.get))


def gap_witness():
    rows = index(read("proofs", HERE / "step52"), "case", "mode", "task", "processor")
    gap = rows["gap", "slot", "4", "5"]
    require(rows["gap", "capacity", "4", "5"]["action"] == "evaluated"
            and gap["action"] == "slot" and gap["link"] == "7"
            and float(gap["L_s"]) < float(gap["U_s"]) < float(gap["full_eft_s"])
            and float(gap["demand_lower_s"]) > float(gap["free_upper_s"])
            >= float(gap["end_s"]) - float(gap["begin_s"]) > 0, "gap proof")
    return [gap]


def reconcile(rows, name, *keys):
    reference = index(read(name, STEP6 / "summary"), *keys)
    for key, row in index(rows, *keys).items():
        expected = reference[key]
        for k in expected.keys() & row.keys():
            value = row[k]
            ok = (isclose(float(expected[k]), value, rel_tol=1e-12, abs_tol=1e-15)
                  if isinstance(value, float) else expected[k] == str(value))
            require(ok, f"{name} {key} {k}: {value} != {expected[k]}")


def rebuild():
    groups, tasks = partitions()
    require(not read("failures"), "inspect failures before rebuilding")
    runs = index(read("runs"), "case", "mode")
    pairs = index(read("pairs"), "case")
    require(all(c in tasks for c, in pairs) and {c for c, _ in runs} == set(tasks), "case coverage")
    counts, timing = pruning(groups, runs)
    placement, prefixes, contrasts, quality = decisions(groups, tasks, pairs, runs)
    timeline, cases = [], []
    events = read("events")
    for case in PROBES:
        for mode in ("full", "joint"):
            subset = [r for r in events if r["case"] == case and r["mode"] == mode]
            cases.append(trace(case, mode, subset, pairs[case,], runs[case, mode]))
            for row in subset:
                timeline.append(dict(**row, delay_s=float(row["start"]) - float(row["ready"]),
                                     shift_s=float(row["start"]) - float(row["planned_start"])))
    details = interventions(pairs, runs, events)
    # Published Step 6 summaries are checked only after independent reconstruction.
    reconcile(timing, "timing", "group", "platform", "baseline", "mode")
    reconcile([dict(**r, platform="msvc", baseline="full") for r in counts],
              "timing", "group", "platform", "baseline", "mode")
    reconcile(placement, "triggers", "group", "mode")
    reconcile(prefixes, "prefixes", "group")
    reconcile(contrasts, "contrasts", "group", "baseline", "mode")
    reconcile(quality, "quality", "group", "mode")
    return dict(pruning=counts, timing=timing, placement=placement, prefixes=prefixes,
                quality=quality, contrasts=contrasts, interventions=details, cases=cases,
                timeline=timeline, gap=gap_witness())


def publish(tables, output=None):
    if output is not None:
        output.mkdir(parents=True, exist_ok=False)
    for name, rows in tables.items():
        buf = io.StringIO()
        writer = csv.DictWriter(buf, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
        if output is None:
            path = HERE / "step7" / (name + ".csv")
            require(path.read_text(encoding="utf-8") == buf.getvalue(), f"mismatch: {path}")
        else:
            (output / (name + ".csv")).write_bytes(buf.getvalue().encode("utf-8"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="new directory; default verifies published CSVs")
    args = parser.parse_args()
    tables = rebuild()
    publish(tables, args.output)
    print("Step 7:", ", ".join(f"{name}={len(rows)}" for name, rows in tables.items()))
