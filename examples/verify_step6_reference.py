"""Check the historical core without switching branches. Step 8.2 uses only development inputs."""
import argparse
import csv
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BASE = "4e959005541a1b83988d8a7f2ac87e55281ca3f5"
PRE_STEP8 = "f66f6134528a9a2aa768fdbdc3776a0e9f2c2841"


def compare(directory, step82=False):
    base = PRE_STEP8 if step82 else BASE
    directory.mkdir(parents=True, exist_ok=False)
    tree = subprocess.check_output(["git", "archive", "--format=zip", base, "cpp/src", "cpp/include"], cwd=ROOT)
    with zipfile.ZipFile(io.BytesIO(tree)) as archive:
        archive.extractall(directory / "original")
    project = """cmake_minimum_required(VERSION 3.16)
project(CompareStep6 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
if(MSVC)
    add_compile_options(/utf-8)
endif()
foreach(name IN ITEMS original current)
    if(name STREQUAL "original")
        set(src "${CMAKE_CURRENT_SOURCE_DIR}/original/cpp")
    else()
        set(src "${ROOT}/cpp")
    endif()
    file(GLOB units "${src}/src/*.cpp")
    list(REMOVE_ITEM units "${src}/src/main.cpp")
    add_executable(${name} "${ROOT}/cpp/tests/step6_reference.cpp" ${units})
    target_include_directories(${name} PRIVATE "${src}/include" "${ROOT}/examples")
endforeach()
"""
    (directory / "CMakeLists.txt").write_text(project, encoding="ascii")
    build = directory / "build"
    subprocess.run(["cmake", "-S", directory, "-B", build, "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_TRY_COMPILE_CONFIGURATION=Release",
                    f"-DROOT={ROOT.as_posix()}"], check=True)
    subprocess.run(["cmake", "--build", build, "--parallel", "5"], check=True)
    split = "dev" if step82 else "holdout"
    methods = (("full", "ordered", "lower", "capacity", "slot") if step82 else
               ("full", "no_queue", "slot", "joint", "x_only", "j_only", "planned", "no_slots"))
    with (ROOT / "examples/step6/manifest.csv").open(encoding="ascii") as f:
        ids = {r["case"] for r in csv.DictReader(f) if r["split"] == split}
    expected = {(i, m) for i in ids for m in methods}
    signatures = {}
    for name in ("original", "current"):
        seen = set()
        exe = name + (".exe" if sys.platform == "win32" else "")
        command = [build / exe] + (["--step82"] if step82 else [])
        with subprocess.Popen(command, stdout=subprocess.PIPE) as proc:
            for line in proc.stdout:
                case, method, row = line.split(b",", 2)
                key = (case.decode("ascii"), method.decode("ascii"))
                sha = hashlib.sha256(row).digest()
                if key in seen or key not in expected or signatures.setdefault(key, sha) != sha:
                    raise RuntimeError(f"first divergent case or invalid key {key}")
                seen.add(key)
        if proc.returncode or seen != expected:
            raise RuntimeError(f"incomplete {name} run")
    print(f"verified {len(signatures)} plans and replays against {base}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="fresh scratch directory")
    parser.add_argument("--step82", action="store_true", help="compare the five planners on development cases")
    args = parser.parse_args()
    compare(args.directory.resolve(), args.step82)
