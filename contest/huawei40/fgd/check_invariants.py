"""Check Duo's wire and memory invariants, then optionally replay online inputs."""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import shlex
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile


HERE = Path(__file__).resolve().parent
DUO_SHA = "ff9c02ad14b9b9ab2120d29123babdb3ae103b26177a9688e02adce6a2e3a1c3"
WIRE = b"// ---------------- Fast POSIX I/O"


def source(path):
    if path.suffix.lower() == ".zip":
        with ZipFile(path) as archive:
            if archive.namelist() != ["Solution.cpp"]:
                raise ValueError(f"{path} must contain Solution.cpp only")
            return archive.read("Solution.cpp")
    return path.read_bytes().replace(b"\r\n", b"\n")


def region(src, start, end=b"\n    }"):
    # Anchors refer to the accepted source's literal lines and indentation.
    # Reject missing or duplicated matches instead of silently checking a copy.
    if src.count(start) != 1:
        raise ValueError(f"Missing or ambiguous anchor {start!r}")
    i = src.index(start)
    j = src.index(end, i) + len(end) if end else len(src)
    return src[i:j]


def check_sources(duo, candidate):
    if sha256(duo).hexdigest() != DUO_SHA:
        raise ValueError("Duo differs from the accepted reference")
    protected = (
        (b"    Segment portion(int b) const {",),
        (b"    int rise(int block) const {",),
        (b"    void advance(int s) {",),
        (b"    bool certify(int i, int v, int g) {",),
        (b"            if (g == avoid || load[g] >= p->concurrency) continue;",
         b"            if (gap < 0) continue;"),
        (b"    bool launch(int i, int v, Plan &out, bool forced = false) {",),
        (b"        if (!busy && count) {",),
        (b"    bool simulate(Plan &plan, double until) {",),
        (b"    bool valid(const Plan &plan, Cost target) const {",),
        (b"struct Controller {", b"\n};"),
        (WIRE, None),
    )
    for anchors in protected:
        if region(duo, *anchors) != region(candidate, *anchors):
            raise ValueError(f"Protected Duo code changed at {anchors[0]!r}")
    print("Duo", DUO_SHA, "identical regions", len(protected),
          "wire SHA-256", sha256(region(candidate, WIRE, None)).hexdigest())


def build(src, exe):
    # Replace the CPU reader only in the test compiler's input. One call is
    # one logical microsecond. The submitted code retains the real CPU clock.
    clock = region(src, b"double cpu() {", b"\n}")
    logical = b"double cpu() { static int64_t step = 0; return double(++step) / 1000000; }"
    cmd = [os.getenv("CXX", "g++"), *shlex.split(os.getenv("CXXFLAGS", "")),
           "-std=c++17", "-O2", "-x", "c++", "-", "-o", str(exe)]
    subprocess.run(cmd, input=src.replace(clock, logical), check=True)


def streams():
    # Keep one request unseen. The -1 sentinel ends each stream before the
    # solver may legally switch to final scheduling.
    for name, caps, slots, arrivals in (
        ("sparse", [32, 16], 2, [0, 0, 3, 14, 38, 67, 101]),
        ("waves", [48, 28, 12], 2, [i // 8 * 12 for i in range(48)]),
        ("pressure", [15, 9], 2, list(range(180))),
    ):
        rows = [f"{len(arrivals) + 1} {len(caps)} {slots}", " ".join(map(str, caps))]
        rounds = arrivals[-1] + 20
        i = 0
        for tick in range(rounds):
            start = i
            while i < len(arrivals) and arrivals[i] == tick:
                i += 1
            rows.append(f"{tick} {i-start}")
            for job in range(start+1, i+1):
                d = 1 + job % 6
                if job % 3:
                    rows.extend([f"{job} 4 4", f"1 {d} {8-d} 2", "1 2 3", "1 3 2", "2 4 4", "3 4 2"])
                else:
                    rows.extend([f"{job} 3 2", f"{d} 2 1", "1 2 4", "2 3 3"])
        yield name, rounds, ("\n".join(rows) + "\n-1\n").encode("ascii")


def replay(exe, data, rounds):
    process = subprocess.run([exe], input=data, capture_output=True, timeout=10, check=True)
    lines = process.stdout.splitlines(keepends=True)
    batches = []
    index = 0
    for tick in range(rounds):
        if index >= len(lines):
            raise ValueError(f"Missing reply at tick {tick}")
        count = int(lines[index])
        if count < 0 or index + count >= len(lines):
            raise ValueError(f"Invalid batch length at tick {tick}")
        batches.append(b"".join(lines[index:index+1+count]))
        index += 1 + count
    if index != len(lines) or index == rounds:
        raise ValueError("Extra replies or no launches")
    return batches


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--duo", type=Path, default=HERE.parent / "duo/Solution.cpp")
    parser.add_argument("--fgd", type=Path, default=HERE / "Solution.cpp")
    parser.add_argument("--behavior", action="store_true", help="compile logical-clock test copies")
    args = parser.parse_args()
    duo, candidate = source(args.duo), source(args.fgd)
    check_sources(duo, candidate)
    if args.behavior:
        with TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "duo", Path(tmp) / "fgd"
            build(duo, a)
            build(candidate, b)
            for name, rounds, data in streams():
                expected = replay(a, data, rounds)
                actual = replay(b, data, rounds)
                for tick, (old, new) in enumerate(zip(expected, actual)):
                    if old != new:
                        raise ValueError(f"{name} replies differ at tick {tick}")
                print(name, rounds, "identical online rounds", sha256(b"".join(actual)).hexdigest())


if __name__ == "__main__":
    main()
