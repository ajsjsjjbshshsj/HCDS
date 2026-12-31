"""Freeze graph identities without scheduling. Audit once, then collect balanced timings."""
import argparse
from collections import Counter, defaultdict
import csv
import gzip
from hashlib import sha256
import io
import json
import math
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from stats_ext import analyze, verify_main_intervals
import workflows
from check_replay87 import verify_replay
from freeze87 import graph_digest
from step6 import ROOT, fingerprint, verify_files

HERE = Path(__file__).resolve().parent
HISTORY = ROOT / "examples/step87"
LOCK = HERE / "freeze.json"
INVENTORY = HERE / "manifest.csv"
PAIRS = {("full","capacity"), ("tight","fast"), ("fast","compact"), ("tight","compact"),
         ("capacity","select"), ("fast","select"), ("compact","select"), ("tight","select")}
METHODS = {"full", "capacity", "tight", "fast", "compact", "select"}
BINARY = ("positions.csv", "dag.txt", "replay.txt", "time1.csv", "time2.csv")
TEXT = ("design.csv", "work.csv", "totals.csv", "clock1.csv", "clock2.csv")
HOSTS = ("msvc", "arm", "gcc")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def records(path):
    opener = gzip.open if path.suffix == ".gz" else open
    with opener(path, "rt", encoding="ascii", newline="") as f:
        yield from csv.DictReader(f)


def encode(rows):
    stream = io.StringIO()
    writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue().encode("ascii")


def raw(path):
    b = path.read_bytes()
    return b if path.suffix == ".gz" else b.replace(b"\r\n", b"\n")


def digest(path):
    return sha256(raw(path)).hexdigest()


def json_bytes(obj):
    return (json.dumps(obj, sort_keys=True, indent=2)+"\n").encode("ascii")


def expected():
    groups = {}
    for first, size, n in ((880100, 48, 100), (880200, 12, 50), (880300, 6, 1500)):
        for i in range(size):
            k = 4 << (i % 4) if n != 1500 else 16 << (i % 2)
            group = f"join_{n}_k{k}_s{first+i}"
            topology = "last" if i%16 < 8 else "middle"
            if n == 100:
                groups[group] = ("join", n, {(topology, p) for p in (8, 16, 32)})
            elif n == 50:
                groups[group] = ("small", n, {("direct", 8), ("middle", 8)})
            else:
                groups[group] = ("large", n, {("middle", 8)})
    for r in records(HERE / "public/manifest.csv"):
        groups["public_"+r["id"]] = (r["family"], int(r["tasks"]),
                                     {(top, p) for top in ("direct", "middle") for p in (8, 16)})
    return groups


def inventory(design, graph):
    # Same canonical edge-set hash as the prior holdout. Weighted identity also
    # preserves input edge order, task memories and individual message sizes.
    from check_replay87 import blocks
    old = {r["shape_sha256"] for name in ("manifest.csv", "history.csv") for r in records(HISTORY/name)}
    public = {"public_"+r["id"]:r for r in records(HERE/"public/manifest.csv")}
    matrix, rows, owner, weight, identifiers, files = expected(), [], {}, {}, set(), set()
    for r, (key, lines) in zip(records(design), blocks(graph), strict=True):
        group = r["group"]
        family, n, variants = matrix[group]
        require(key == r["case"] and key not in identifiers, "unexpected case")
        identifiers.add(key)
        variants.remove((r["topology"], int(r["processors"])))
        tasks = [(int(t), float(w), float(m)) for tag,t,w,m in (v for v in lines if v[0] == "task")]
        edges = [(int(u), int(v), float(b)) for tag,u,v,b in (v for v in lines if v[0] == "edge")]
        require(n == len(tasks) == int(r["tasks"]) and len(edges) == int(r["edges"])
                and [i for i,_,_ in tasks] == list(range(n)), "invalid graph dimensions")
        require(len([v for v in lines if v[0] == "processor"]) == int(r["processors"]),
                "wrong processor count")
        work = 0.
        for _, w, _ in tasks:
            work += w
        require(float(r["work_mi"]) == work and sum(int(b) for _,_,b in edges) == float(r["bytes"]),
                "work or data budget changed")
        shape = graph_digest(n, [(u,v) for u,v,_ in edges])
        require(shape not in old and owner.setdefault(shape, group) == group, "reused shape "+group)
        if group in public:
            source = public[group]
            payload = (HERE/"public"/(source["id"]+".txt")).read_text(encoding="ascii").splitlines()
            require(shape == source["numbered_shape_sha256"] and
                    [(w,m) for _,w,m in tasks] == [tuple(map(float,s.split())) for s in payload[1:n+1]]
                    and sorted(edges) == sorted(tuple(map(float,s.split())) for s in payload[1+n:]),
                    "workflow conversion changed")
        def canonical(items):
            return sha256("".join(x[0]+" "+" ".join(float(v).hex() for v in x[1:])+"\n"
                                  for x in items).encode("ascii")).hexdigest()
        dag = canonical(x for x in lines if x[0] in ("task","edge"))
        complete = canonical(lines)
        require(complete not in files and weight.setdefault(group,dag) == dag, "inconsistent DAG or input")
        files.add(complete)
        rows.append(dict(case=key, group=group, family=family, processors=int(r["processors"]),
                         tasks=n, edges=len(edges), topology=r["topology"], seed=r["seed"],
                         degree=r["degree"], arrival=r["arrival"], shape_sha256=shape, dag_sha256=dag,
                         input_sha256=complete))
    require(len(rows) == 206 and len(owner) == 74 and all(not m[2] for m in matrix.values()),
            "missing base or variant")
    return rows


def sources():
    prior = json.loads((HISTORY/"frozen.json").read_text(encoding="utf-8"))["sources"]
    verify_files(ROOT, prior)
    paths = [HERE / s for s in ("CMakeLists.txt", "overlay.py", "study.cpp", "select_gate.h",
                               "compact_scan.h", "test_compact.cpp", "workflows.py", "stats_ext.py", "bench.py")]
    paths.extend(p for p in (HERE/"public").rglob("*") if p.is_file())
    paths += [ROOT / name for name in ("docs/window_protocol.md", "docs/window_statistics.md",
              "docs/window_algorithm.md", "docs/window_sources.md", ".github/workflows/window-study.yml")]
    paths += [HISTORY / f for f in ("frozen.json", "manifest.csv", "history.csv")]
    paths += list((ROOT/"cpp/src").glob("*.cpp"))
    return {p.relative_to(ROOT).as_posix():digest(p) for p in paths}


def check_freeze():
    workflows.verify()
    lock = json.loads(LOCK.read_bytes())
    require(lock["sources"] == sources() and lock["inventory"] == digest(INVENTORY),
            "source or manifest drift")
    return list(records(INVENTORY))


def executable(build):
    exe = build / ("window_study.exe" if os.name == "nt" else "window_study")
    cache = (build/"CMakeCache.txt").read_text(encoding="utf-8")
    require("CMAKE_BUILD_TYPE:STRING=Release" in cache and exe.is_file(), "need Release single-config build")
    return exe.resolve()


def invoke(exe, phase, path):
    print("phase", phase, flush=True)
    subprocess.run([exe,phase,path,HERE/"public"],check=True)


def freeze(build):
    workflows.verify()
    with TemporaryDirectory() as temp:
        out = Path(temp)
        invoke(executable(build),"catalog",out)
        data = encode(inventory(out/"design.csv", out/"dag.txt"))
    lock = json_bytes(dict(sources=sources(), inventory=sha256(data).hexdigest(),
                           pairs=sorted(PAIRS), seeds=[8806101,8806102], base="6b0fc45"))
    if LOCK.exists() or INVENTORY.exists():
        require(data == raw(INVENTORY) and lock == raw(LOCK), "refuse to replace frozen study")
    else:
        INVENTORY.write_bytes(data)
        LOCK.write_bytes(lock)
    print("locked 74 bases / 206 configurations")


def audit(path, manifest, compressed):
    suffix = ".gz" if compressed else ""
    totals = list(records(path/"totals.csv"))
    require([r["case"] for r in manifest] == [r["case"] for r in totals], "missing replay totals")
    inputs = {r["case"]: dict(r, **s) for r, s in zip(manifest, totals)}
    verify_replay(path/("replay.txt"+suffix), inputs)
    decisions = iter(records(path/("positions.csv"+suffix)))
    work = iter(records(path/"work.csv"))
    ties = positions = saved = retained = 0
    for key, info in inputs.items():
        n, m = int(info["tasks"]), int(info["processors"])
        counts = Counter()
        tasks = set()
        for _ in range(n):
            winner = best = previous = None
            seen = set()
            for visit in range(m):
                r = next(decisions)
                t, p = int(r["task"]), int(r["p"])
                l, eft = float(r["l"]), float(r["eft"])
                u = float(r["u"]) if r["u"] else None
                if not visit:
                    require(0 <= t < n and t not in tasks, "duplicate task")
                    tasks.add(t)
                    task, winner = t, int(r["winner"])
                require(r["case"] == key and task == t and int(r["visit"]) == visit
                        and int(r["winner"]) == winner and 0 <= p < m and p not in seen
                        and (previous is None or previous < (l,p)), "invalid order")
                require(0 <= l <= eft and math.isfinite(eft) and u == (best[0] if best else None),
                        "incorrect incumbent or lower bound")
                seen.add(p)
                previous = (l,p)
                flags = {a:int(r[a]) for a in ("capacity","tight","fast","compact","select","sub","gate","used")}
                require(set(flags.values()) <= {0,1}, "invalid flag")
                require(flags["tight"] + flags["sub"] == flags["fast"] == flags["compact"]
                        and flags["used"] == flags["sub"]*flags["gate"]
                        and flags["select"] == flags["tight"]+flags["used"], "invalid cut sets")
                if flags["gate"]:
                    require(int(r["remote"]) >= 8 and u is not None and 0 <= u-l <= float(r["duration"]),
                            "gate opened outside its bounds")
                if u is None or eft <= u:
                    require(not any(flags[k] for k in METHODS-{"full"}), "removed a possible winner")
                counts.update(flags)
                ties += eft == u
                positions += 1
                best = min(best, (eft,p)) if best else (eft,p)
            require(best[1] == winner, "winner changed")
        saved += counts["sub"]
        retained += counts["used"]
        methods = {}
        for _ in METHODS:
            r = next(work)
            method = r["method"]
            require(r["case"] == key and method in METHODS and method not in methods
                    and int(r["feasible"]) == n*m and int(r["evaluated"]) == n*m-counts[method]
                    and int(r["capacity"])+int(r["lower"]) == counts[method]
                    and float(r["makespan_s"]) == float(info["makespan_s"]), "bad audit record")
            methods[method] = r
        for method in ("fast","compact","select"):
            require(int(methods[method]["subwindow"]) == counts["used" if method=="select" else "sub"],
                    "bad subwindow total")
        require(methods["fast"]["trial_hops"] == methods["compact"]["trial_hops"], "trial work changed")
    require(next(decisions,None) is None and next(work,None) is None, "unexpected extra records")
    print("verified", positions, "positions,", ties, "ties,", saved, "extra,", retained, "selected",flush=True)


def statistics(path, manifest, host, write):
    sample = []
    for i in (1,2):
        clock, = list(records(path/f"clock{i}.csv"))
        tick = int(clock["resolution_ns"])
        require(int(clock["process"]) == i and int(clock["seed"]) == 8806100+i and tick>0, "bad clock")
        for r in records(path/f"time{i}.csv.gz"):
            require(int(r["process"]) == i and min(int(r["a_ns"]), int(r["b_ns"])) >= tick,
                    "clock resolution failure")
            sample.append(r)
    require({(r["a"],r["b"]) for r in sample} == PAIRS, "wrong comparison family")
    confirm = host != "gcc"
    cases, summary = analyze(sample, manifest, confirmatory=confirm)
    if confirm:
        verify_main_intervals(sample,manifest,summary)
    for name, rows in (("cases",cases), ("summary",summary)):
        file = path/(name+".csv")
        if write:
            file.write_bytes(encode(rows))
        else:
            require(raw(file) == encode(rows), "paired estimates changed: "+name)
    print(host, len(sample), "paired rounds,", len(cases), "cases/pairs,", len(summary), "stratified rows")


def cpu():
    if os.name == "nt":
        import winreg
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                            r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
            return winreg.QueryValueEx(key,"ProcessorNameString")[0].strip()
    info = subprocess.check_output(["lscpu"], text=True, env=dict(os.environ, LC_ALL="C"))
    return next((line.split(":",1)[1].strip() for line in info.splitlines() if line.startswith("Model name:")),
                platform.machine())


def artifact_hashes(path):
    names = [f+".gz" for f in BINARY]+list(TEXT)+["cases.csv","summary.csv"]
    return {name:digest(path/name) for name in names}


def run(build, host, path):
    manifest = check_freeze()
    exe = executable(build)
    require(host in HOSTS and (host=="msvc") == (os.name=="nt"), "invalid host")
    require(host != "arm" or platform.machine() == "aarch64", "expected Linux AArch64")
    compiler, = list((build/"CMakeFiles").glob("*/CMakeCXXCompiler.cmake"))
    fields = ("CMAKE_CXX_COMPILER_ID", "CMAKE_CXX_COMPILER_VERSION")
    metadata = {k:next(r.split('"')[1] for r in compiler.read_text().splitlines()
                       if r.startswith("set("+k+" ")) for k in fields}
    require(metadata[fields[0]] == ("MSVC" if host == "msvc" else "GNU"), "unexpected compiler")
    commit = subprocess.check_output(["git","rev-parse","HEAD"], cwd=ROOT, text=True).strip()
    info = dict(host=host,cpu=cpu(),architecture=platform.machine(),system=platform.system(),
                release=platform.release(),compiler=metadata,python=platform.python_version(),
                binary=sha256(exe.read_bytes()).hexdigest(),lock=digest(LOCK),commit=commit,
                run_id=os.environ.get("GITHUB_RUN_ID"))
    path.mkdir(parents=True,exist_ok=False)
    (path/"environment.json").write_bytes(json_bytes(info))
    invoke(exe,"catalog",path)
    require(encode(inventory(path/"design.csv",path/"dag.txt")) == raw(INVENTORY), "changed input")
    invoke(exe,"audit",path)
    audit(path,manifest,False)
    for phase in ("1","2"):
        invoke(exe,phase,path)
    require(info["binary"] == sha256(exe.read_bytes()).hexdigest(), "executable changed")
    for name in BINARY:
        with (path/name).open("rb") as src, gzip.GzipFile(filename=str(path/(name+".gz")),
                                                          mode="xb", compresslevel=6,mtime=0) as dst:
            shutil.copyfileobj(src,dst)
    statistics(path,manifest,host,True)
    (path/"run.json").write_bytes(json_bytes(dict(info,files=artifact_hashes(path))))


def verify(path):
    manifest = check_freeze()
    info = json.loads((path/"run.json").read_bytes())
    require(info["host"] in HOSTS and info["lock"] == digest(LOCK) and
            info["files"] == artifact_hashes(path), "run fingerprint mismatch")
    require(encode(inventory(path/"design.csv",path/"dag.txt.gz")) == raw(INVENTORY), "changed graph")
    audit(path,manifest,True)
    statistics(path,manifest,info["host"],False)


def export(src, dest):
    verify(src)
    dest.mkdir(parents=True,exist_ok=False)
    for name in [*artifact_hashes(src), "run.json"]:
        shutil.copyfile(src/name,dest/name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("freeze","verify","run","export"))
    parser.add_argument("path", type=Path)
    parser.add_argument("--host",choices=HOSTS)
    parser.add_argument("--output",type=Path)
    args = parser.parse_args()
    if args.mode == "freeze":
        freeze(args.path)
    elif args.mode == "run":
        run(args.path,args.host,args.output)
    elif args.mode == "export":
        export(args.path,args.output)
    else:
        verify(args.path)
