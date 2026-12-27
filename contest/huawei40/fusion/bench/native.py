"""Native Linux setup for matched protocol tests. Cached executables are local only."""
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile
import os
import shlex
import subprocess
import tempfile

SOURCES = dict(
    opt=("Solution_optimized.cpp", "0be6529c373494e65af70a9027bf85ede3a713b8223f8013405c9577d9c73240"),
    exp=("huawei40-p4-experiment.zip", "34854cbfa0dd76f7c30e9bd8ca424f2d4dff11fab08d7c8242f2e33bfac5ac93"),
    v2=("Solution_v2.zip", "e8578e037fef0d1d5607674548eab33a37edb54df37ad63c65fc68499eedffc9"),
    data=("huawei40-p4-check.zip", "064adf62f924cfd573f582c9110939af34ecc16e09f4be98c24948f11a7081f4")
)
INPUT = Path(os.getenv("HW40_INPUT", "/mnt/f/Downloads"))
CONTEST = Path(os.getenv("HW40_CONTEST", "/mnt/f/HCDS-huawei40/contest/huawei40"))
CACHE = Path(os.getenv("HW40_CACHE", Path(__file__).resolve().parent / ".build")).resolve()


def verified(key):
    name, digest = SOURCES[key]
    path = INPUT/name
    if sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError("unexpected file " + str(path))
    return path


def source(path):
    if path.suffix == ".zip":
        with ZipFile(path) as z:
            if z.namelist() != ["Solution.cpp"]:
                raise ValueError("submission ZIP must contain Solution.cpp only")
            return z.read("Solution.cpp")
    return path.read_bytes()


def prepare(mode, solution=None, extra=""):
    tools = [os.environ.get("CXX", "g++"), *shlex.split(os.environ.get("CXXFLAGS", "")),
             "-std=c++17", "-O2"]
    version = subprocess.check_output(tools+["--version"], text=True).splitlines()[0]
    print(version, flush=True)
    CACHE.mkdir(exist_ok=True, parents=True)
    deps = [CONTEST / "src" / name for name in
            ("local.cpp", "judge.cpp", "problem.cpp", "baseline.cpp",
             "baseline.hpp", "problem.hpp", "judge.hpp")]
    selected = ("opt", "exp", "v2") if mode == "originals" else (mode,)
    exes = {}
    for name in ("judge", *selected):
        flags = tools if name == "judge" else tools + shlex.split(extra)
        if name == "judge":
            data = b"\n".join(f.read_bytes() for f in deps)
            command, stdin = deps[:4], None
        else:
            data = source(solution if solution else verified(name))
            command, stdin = ["-x", "c++", "-"], data
        digest = sha256(data).hexdigest()
        binary = sha256((repr(flags)+version+digest).encode()).hexdigest()
        out = CACHE / ("hw40-"+binary[:24])
        if not out.exists():
            with tempfile.TemporaryDirectory(dir=CACHE) as tmp:
                staging = Path(tmp)/"program"
                subprocess.run([*flags, *command, "-o", staging], input=stdin, check=True)
                staging.replace(out)
        print(name, digest, out.name, flush=True)
        exes[name] = out, digest
    return exes


if __name__ == "__main__":
    prepare("originals")
