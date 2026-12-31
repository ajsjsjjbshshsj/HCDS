"""Audit every held-out position and reconstruct the prespecified paired summaries."""
from collections import Counter
from itertools import groupby

import freeze87
import statistics87
from check_replay87 import verify_replay
from summarize_step82 import read, read_process, require, TIMING
from summarize_step85 import POSITIONS as GATE_HEADER
import summarize_step86 as core

SLOT_HEADER = ("case,method,prefix,task,processor,visit,winner,action,checks,incumbent_s,lower_s,eft_s,"
               "indegree,routes,hops,shared_links,deadlines,old_upstream,proof_link,latest_start_s,"
               "window_start_s,window_end_s,demand_s,available_s")
CONTROLS = "case,method,feasible,evaluated,lower,capacity,slot,zero,numeric,records"
EXTRA = ("slot", "pressure", "predict", "shadow")
CONTRASTS = (
    ("full", "capacity"), ("full", "fast"), ("full", "multi"), ("lower", "capacity"),
    ("lower", "fast"), ("lower", "multi"), ("capacity", "fast"), ("capacity", "multi"),
    ("slot", "fast"), ("tight", "fast"), ("tight", "packed"), ("packed", "fast"),
    ("single", "multi"), ("single", "relax"), ("fast", "multi"), ("pressure", "multi"),
    ("predict", "multi"), ("shadow", "multi"),
)
PAIRS = [(core.label(a), core.label(b)) for a, b in CONTRASTS]
KEY = "case prefix task processor visit winner incumbent_s lower_s eft_s".split()


def aligned(a, b):
    return all(a[k] == b[k] for k in KEY)


def verify_extra(directory, inputs, audit):
    for row in read(directory, "controls", CONTROLS):
        i, m = row["case"], row["method"]
        key = i, core.label(m)
        require(i in inputs and m in EXTRA and key not in audit, "unknown/duplicate control")
        v = {k: int(row[k]) for k in CONTROLS.split(",")[2:]}
        required = audit[i, core.label("full")]["feasible"]
        require(v["feasible"] == required == sum(v[k] for k in ("evaluated","lower","capacity","slot"))
                and min(v.values()) >= 0 and v["records"] == 0
                and (m == "slot" or v["slot"] == 0)
                and (m != "shadow" or v["evaluated"] == required), "bad control totals")
        audit[key] = v
    require(len(audit) == len(inputs)*(len(core.METHODS)+len(EXTRA)), "missing controls")
    slots = read(directory, "positions_slot", SLOT_HEADER)
    gates = read(directory, "positions_controls", GATE_HEADER)
    seen, overlap = set(), {}
    for i, block in groupby(read(directory, "positions", core.POSITIONS), lambda x:x["case"]):
        require(i in inputs and i not in seen, "bad candidate ledger")
        seen.add(i)
        eligible = []
        events = Counter()
        for x in block:
            y = next(slots, None)
            require(y and y["method"] == "slot" and aligned(x, y)
                    and y["action"] in ("lower", "capacity", "slot", "evaluated", "numeric", "zero")
                    and int(y["action"] == "lower") == int(x["lower"]), "changed slot position")
            events[y["action"]] += 1
            if y["action"] in ("capacity","slot"):
                require(float(y["demand_s"]) > float(y["available_s"]) >= 0
                        and float(y["eft_s"]) > float(y["incumbent_s"]), "unsafe slot proof")
            if int(x["bin"]) >= 0:
                eligible.append(x)
            events["slot_only"] += y["action"] in ("lower","capacity","slot") and x["fast"] == "0"
            events["fast_only"] += y["action"] in ("evaluated","zero","numeric") and x["fast"] == "1"
        events["evaluated"] += events["zero"] + events["numeric"]
        require(all(events[k] == audit[i, core.label("slot")][k]
                    for k in ("lower","capacity","slot","evaluated","zero","numeric")), "wrong slot actions")
        overlap[i] = events
        for m in EXTRA[1:]:
            hits = 0
            for x in eligible:
                y = next(gates, None)
                require(y and aligned(x, y) and y["method"] == m and y["bin1"] == x["bin"]
                        and y["hit1"] == x["tight"] and int(y["hit2"]) == int(x["fast"])-int(x["tight"])
                        and y["on1"] in ("0","1") and y["on2"] in ("0","1"), "changed control visit")
                second = y["on1"] == "1" and x["tight"] == x["tight_numeric"] == "0"
                require(y["bin2"] == (x["bin"] if second else "-1")
                        and (second or y["on2"] == "0"), "invalid second gate")
                cut = (y["on1"] == y["hit1"] == "1") or (y["on2"] == y["hit2"] == "1")
                hits += cut
                if m != "pressure":
                    require(cut == bool(int(x["multi"])), "frozen gates disagree")
            if m != "shadow":
                require(hits == audit[i, core.label(m)]["capacity"] and
                        audit[i, core.label(m)]["lower"] == events["lower"], "changed gate counts")
    require(seen == inputs.keys() and next(slots, None) is None and next(gates, None) is None,
            "missing or extra positions")
    return overlap


def preflight(directory):
    inputs, audit, (masks, gates, counts) = core.preflight(directory)
    frozen = freeze87.rows(freeze87.BASE / "manifest.csv")
    require(len(inputs) == len(frozen) and not freeze87.rows(directory / "rejected.csv"),
            "missing or rejected holdout")
    for r in frozen:
        i = r["case"]
        require(i in inputs and all(inputs[i][k] == value for k, value in r.items() if k in inputs[i]),
                "audit design drift "+i)
    replay = directory / ("replay.txt.gz" if (directory / "replay.txt.gz").exists() else "replay.txt")
    verify_replay(replay, inputs)
    overlap = verify_extra(directory,inputs,audit)
    return inputs, audit, masks, gates, counts, overlap


def summarize(directory):
    inputs, audit, masks, gates, counts, overlap = preflight(directory)
    measurements = []
    for p in (1, 2):
        read_process(directory, p, inputs, audit, pairs=PAIRS, seed_base=8706100)
        measurements.extend(read(directory, f"timings{p}", TIMING))
    cases, groups = statistics87.summarize(inputs, measurements)
    decisions, gains, work, outcomes = [], [], [], []
    for i in inputs:
        change = core.gains(i,[i],masks,"tight","fast")
        first, second = gates[i]["multi",1], gates[i]["multi",2]
        outcomes.append(dict(case=i, ties=counts[i]["ties"], added=change["added"],
                             lost=change["lost"], fast_only_vs_slot=overlap[i]["fast_only"],
                             slot_only_vs_fast=overlap[i]["slot_only"], arrived=first["arrived"],
                             enabled=first["enabled"], missed=first["missed"], on2=second["enabled"]))
    for g, ids in statistics87.strata(inputs).items():
        for m in core.METHODS + EXTRA:
            items = [audit[i,core.label(m)] for i in ids]
            totals = {k: (max if k == "peak_bytes" else sum)(r[k] for r in items)
                      for k in items[0]}
            work.append(dict(group=g, method=m, n=len(ids),
                             **{k:totals.get(k) for k in core.COUNTS + ["slot"]},
                             ties=sum(counts[i]["ties"] for i in ids)))
        for m, k in (("multi",1), ("multi",2), ("relax",1)):
            decisions.append(core.summarize_gates(g,ids,gates,m,k))
        gains.extend(core.gains(g,ids,masks,a,b) for a,b in CONTRASTS if a not in EXTRA)
    return dict(cases=cases, groups=groups, gates=decisions, work=work, gains=gains, outcomes=outcomes)
