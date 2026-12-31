"""Rebuild the authoritative Step 8.7 per-case opportunity table from raw positions.

The locked outcomes.csv exposes a zero default for a missing Counter key.
Keep it as an audit artifact only. This pass does not modify the locked run.
"""
import argparse
from collections import Counter
from itertools import groupby
from pathlib import Path

from freeze87 import rows, save
from statistics87 import strata
from summarize_step82 import read, require
from summarize_step86 import POSITIONS, gate_model


def count(block, model):
    v = Counter()
    for r in block:
        k = int(r["bin"])
        if k == -1:
            continue
        n, on, relax = model[1,k]
        tight, fast, multi = (int(r[m]) for m in ("tight","fast","multi"))
        require(multi == int(tight and on) and multi <= tight <= fast, "wrong frozen action")
        v["arrived"] += 1
        v["enabled"] += int(on)
        v["possible"] += tight
        v["hits"] += multi
        v["missed"] += tight - multi
        v["unseen_missed"] += tight if n == 0 else 0
        v["thin_missed"] += tight if n < 32 else 0
        v["relax_missed"] += tight if not relax else 0
        v["before_gate"] += int(not on)*(fast-tight)
        v["reached_missed"] += int(on)*(fast-tight)
    return v


def rebuild(directory):
    inputs = {r["case"]:r for r in rows(directory/"inputs.csv")}
    old = {r["case"]:r for r in rows(directory/"outcomes.csv")}
    audit = {(r["case"],r["method"]):int(r["evaluated"]) for r in rows(directory/"audit.csv")}
    gates = {(r["group"],r["method"],r["level"]):r for r in rows(directory/"gates.csv")}
    require(inputs.keys() == old.keys(), "different case inventories")
    model, result = gate_model(), {}
    stream = read(directory, "positions", POSITIONS)
    for name, block in groupby(stream, lambda r:r["case"]):
        require(name not in result and name in old, "unexpected block")
        v = count(block,model)
        require(v["possible"]-v["hits"] == v["missed"] ==
                audit[name,"multi"]-audit[name,"tight"] and
                v["relax_missed"] == audit[name,"relax"]-audit[name,"tight"] and
                v["before_gate"] + v["reached_missed"] == int(old[name]["added"])
                and int(old[name]["on2"]) == 0, "inconsistent per-case opportunities")
        require(all(int(old[name][k]) == v[k] for k in ("arrived","enabled")), "gate count drift")
        result[name] = dict(old[name], **{k:str(v[k]) for k in
            ("possible","hits","missed","thin_missed","unseen_missed",
             "relax_missed","before_gate","reached_missed")})
    require(result.keys() == inputs.keys(), "incomplete per-case table")
    for g, names in strata(inputs).items():
        checks = [(k,"multi","1",k) for k in ("arrived","enabled","possible","hits","missed","thin_missed")]
        checks += [("relax_missed","relax","1","missed"), ("before_gate","multi","2","before_gate"),
                   ("reached_missed","multi","2","missed")]
        for field, method, level, key in checks:
            require(sum(int(result[i][field]) for i in names) == int(gates[g,method,level][key]),
                    "per-case / grouped mismatch "+g+"/"+field)
    return list(result.values())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory",type=Path, help="archive with raw files and tables together")
    parser.add_argument("--write",action="store_true", help="write a new opportunities.csv")
    args = parser.parse_args()
    output = args.directory/"opportunities.csv"
    rebuilt = rebuild(args.directory)
    if args.write:
        save(output, rebuilt)
    require(rows(output) == rebuilt, "per-case opportunity table changed")
    print(len(rebuilt),"cases, first-stage missed",sum(int(r["missed"]) for r in rebuilt))
