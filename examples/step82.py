"""Run the Step 8.2–8.5 release benchmark on the two development seeds only."""
import argparse
import csv
import gzip
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys

from step6 import REFERENCE, ROOT, catalog, fingerprint
from summarize_step82 import METHODS, development, read_audit, require


def cpu_model():
    if os.name == "nt":
        import winreg
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                            r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
            return winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()
    cpuinfo = Path("/proc/cpuinfo")
    if cpuinfo.exists():
        for line in cpuinfo.read_text().splitlines():
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    return platform.processor()


def environment(build, exe, step83=False, step84=False, step85=False):
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    flags = dict(re.findall(r"^(CMAKE_\w+):\w+=(.*)$", cache, flags=re.M))
    require(flags["CMAKE_BUILD_TYPE"] == "Release", "use a single-config Release build")
    info, = (build / "CMakeFiles").glob("*/CMakeCXXCompiler.cmake")
    compiler = info.read_text(encoding="utf-8")
    paths = [ROOT / "CMakeLists.txt", *ROOT.glob("cpp/src/*.*"), *ROOT.glob("cpp/include/hcds/*.h")]
    paths += [ROOT / "cpp/tests" / f"{s}.h" for s in ("compare_schedules", "test_support", "verify_pruning")]
    paths += [*ROOT.glob("examples/*.h"), ROOT / "examples/step82_experiment.cpp",
              ROOT / "examples/step6_inputs.cpp", ROOT / "examples/step6/manifest.csv",
              ROOT / "docs/step82_protocol.md", Path(__file__).resolve()]
    if step85:
        paths += [ROOT / "docs/step85_protocol.md", ROOT / "docs/step84_scan.md",
                  *ROOT.glob("cpp/tests/test_step85*.cpp"), ROOT / "examples/step85_calibration.cpp",
                  ROOT / "examples/calibrate_step85.py", ROOT / "examples/summarize_step85.py",
                  ROOT / "examples/summarize_step84.py", ROOT / "examples/step85/model.csv",
                  ROOT / "examples/summarize_step82.py", ROOT / "examples/verify_step82.py"]
    if step84:
        paths += [ROOT / "docs/step84_protocol.md", ROOT / "docs/step84_scan.md",
                  ROOT / "cpp/tests/test_step84.cpp", ROOT / "cpp/tests/test_window_scan.cpp",
                  ROOT / "cpp/tests/test_step84_audit.cpp", ROOT / "examples/summarize_step84.py",
                  ROOT / "examples/summarize_step82.py", ROOT / "examples/verify_step82.py"]
    if step83:
        paths += [ROOT / "docs/step83_protocol.md", ROOT / "docs/step83_safety.md"]
    return {
        "os": platform.platform(), "cpu": cpu_model(), "architecture": platform.machine(),
        "compiler": re.search(r'set\(CMAKE_CXX_COMPILER_ID "([^"]+)"', compiler)[1],
        "version": re.search(r'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"', compiler)[1],
        "flags": [flags[k] for k in ("CMAKE_CXX_FLAGS", "CMAKE_CXX_FLAGS_RELEASE")],
        "timer": "std::chrono::steady_clock", "warmup_pairs": 1, "rounds": 10,
        "executable_sha256": hashlib.sha256(exe.read_bytes()).hexdigest(),
        "sources": {f.relative_to(ROOT).as_posix(): fingerprint(f) for f in sorted(paths)},
        "processes": {},
    }


def check_historical(audit, step83=False):
    """Historical reference is read-only. Never update Step 6 digests or clocks."""
    if step83:
        audit = {key: v for key, v in audit.items() if key[1].split(".")[0] in METHODS}
    with (REFERENCE / "dev/runs.csv").open(encoding="ascii", newline="") as stream:
        seen = set()
        for r in csv.DictReader(stream):
            m = r["mode"]
            if m not in METHODS:
                continue
            key = r["case"], m + ".detail.cold"
            v = audit[key]
            require(key not in seen and v["evaluated"] == int(r["trials"])
                    and v["makespan_s"] == float(r["makespan_s"]), f"Step 6 mismatch {key}")
            seen.add(key)
        require(len(seen) * 4 == len(audit), "incomplete Step 6 development reference")
    with (REFERENCE / "dev/pruning.csv").open(encoding="ascii", newline="") as stream:
        for r in csv.DictReader(stream):
            key = r["case"], r["mode"] + ".detail.cold"
            require(all(audit[key][k] == int(r[k]) for k in
                        ("feasible", "lower", "capacity", "slot", "zero", "numeric")),
                    f"Step 6 pruning mismatch {key}")


def archive(raw, target, meta):
    target.mkdir()
    for path in sorted(raw.glob("*.csv")):
        if path.stem.startswith(("timings", "positions", "trials")):
            with path.open("rb") as src, (target / (path.name + ".gz")).open("xb") as dest:
                with gzip.GzipFile(filename="", mode="wb", fileobj=dest, mtime=0) as compressed:
                    shutil.copyfileobj(src, compressed)
        else:
            shutil.copyfile(path, target / path.name)
    meta["data"] = {p.name: fingerprint(p) if p.suffix == ".csv" else
                    hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(target.iterdir())}
    with (target / "run.json").open("x", encoding="utf-8", newline="\n") as f:
        json.dump(meta, f, indent=2, sort_keys=True)
        f.write("\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path, help="new directory for a single build")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--step85", action="store_true", help="run the adaptive screening experiment")
    group.add_argument("--step84", action="store_true", help="run the capacity window experiment")
    group.add_argument("--step83", action="store_true", help="run the pre-route and stop experiment")
    args = parser.parse_args()
    if args.step85:
        stage = "step85"
        from summarize_step85 import read_audit as audit_reader
    elif args.step84:
        stage = "step84"
        from summarize_step84 import read_audit as audit_reader
    elif args.step83:
        stage = "step83"
        from summarize_step83 import read_audit as audit_reader
    else:
        stage = "step82"
        audit_reader = read_audit
    extra = [] if stage == "step82" else ["--" + stage]
    build = args.build.resolve()
    extension = ".exe" if os.name == "nt" else ""
    exe = build / ("step82_experiment" + extension)
    cases = development()
    inputs = catalog(build / ("step6_inputs" + extension))
    require([r for r in inputs if r["split"] == "dev"] == list(cases.values()), "dev manifest mismatch")
    config = dict(step83=args.step83, step84=args.step84, step85=args.step85)
    meta = environment(build, exe, **config)
    args.output.mkdir(parents=True, exist_ok=False)
    raw = args.output / "raw"
    raw.mkdir()
    for action in ("audit", "1", "2"):
        require(hashlib.sha256(exe.read_bytes()).hexdigest() == meta["executable_sha256"],
                "binary changed between phases")
        with subprocess.Popen([exe, raw, action, *extra], stderr=subprocess.PIPE, encoding="utf-8",
                              errors="replace") as child:
            meta["processes"][action] = child.pid
            _, error = child.communicate()
            if child.returncode:
                (raw / "failure.txt").write_text(error, encoding="utf-8")
                raise RuntimeError(f"{action} failed, timings rejected: {error}")
        if action == "audit":
            check_historical(audit_reader(raw, cases), step83=stage != "step82")
            print("matched 176 Step 6 development references, beginning paired timing", flush=True)
    require(environment(build, exe, **config)["sources"] == meta["sources"], "source changed during timing")
    archive(raw, args.output / "data", meta)
    summary = Path(__file__).with_name(f"summarize_{stage}.py")
    subprocess.run([sys.executable, "-B", summary, args.output / "data", args.output / "summary"], check=True)


if __name__ == "__main__":
    main()
