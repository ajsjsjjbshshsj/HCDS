"""Post-hoc unmeasured control. Only fix the order of equal (release, deadline) keys."""
import argparse
import gzip
from pathlib import Path
import subprocess

from bench import HERE, ROOT, check_freeze, executable, records, require
from overlay import replace


def prepare(build):
    # The generated .cpp uses a quoted include, so the adjacent copy shadows
    # the original only in this separate diagnostic build.
    path = build / "overlay"
    require((path / "sp_tca_heft_scheduler.cpp").is_file(), "configure the extension first")
    target = path / "compact_scan.h"
    require(not target.exists() and not (build/"run").exists()
            and not any(build.glob("window_study*")), "use a fresh probe build")
    source = (HERE / "compact_scan.h").read_text(encoding="utf-8")
    target.write_text(replace(source, "std::sort(order,", "std::stable_sort(order,"),
                      encoding="utf-8", newline="\n")


def audit(build, tag):
    exe = executable(build)
    out = build/"untimed"
    out.mkdir(exist_ok=False)
    for mode in ("catalog","audit"):
        subprocess.run([exe,mode,out,HERE/"public"],check=True,cwd=ROOT)
    for name in ("dag.txt","positions.csv","replay.txt"):
        with gzip.open(HERE/"results"/tag/(name+".gz"),"rb") as base:
            require((out/name).read_bytes() == base.read(), "changed " + name)
    src = list(records(HERE/"results"/tag/"work.csv"))
    probe = list(records(out/"work.csv"))
    require(len(src) == len(probe), "incomplete probe")
    changed = 0
    for a,b in zip(src,probe):
        delta = {k for k in a if a[k]!=b[k]}
        if delta:
            require(a["method"] == "compact" and delta == {"windows","queries"},
                    "unexpected difference under stable ordering")
            changed += 1
    print(tag, "altered counts",changed)


def compare(first, second):
    def core(path):
        return [{k:v for k,v in r.items() if k != "peak_bytes"}
                for r in records(path/"untimed/work.csv")]
    a = core(first)
    require(len(a)==206*6 and a == core(second), "work differs even under stable ordering")
    totals = [sum(int(r[k]) for r in a if r["method"]=="compact") for k in ("windows","queries")]
    print("stable scan and query counts agree", *totals)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode",choices=("prepare","audit","compare"))
    p.add_argument("build",type=Path)
    p.add_argument("other",nargs="?")
    args = p.parse_args()
    check_freeze()
    if args.mode == "prepare":
        prepare(args.build.resolve())
    elif args.mode == "audit":
        require(args.other in ("msvc", "gcc"), "choose a local host")
        audit(args.build.resolve(),args.other)
    else:
        compare(args.build,Path(args.other))
