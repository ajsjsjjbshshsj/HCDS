"""Check the three permitted suffix additions. Optionally compare deterministic online replays."""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
from zipfile import ZipFile


HERE = Path(__file__).resolve().parent
DUO_SHA = "ff9c02ad14b9b9ab2120d29123babdb3ae103b26177a9688e02adce6a2e3a1c3"
ANCHORS = (
    b"  public:\n    SuffixRepair(const Problem",
    b"    void solve(const Plan &fixed) {",
    b'#ifdef FUSION_STATS\n        std::fprintf(stderr, "suffix=%d',
)
INSERT = re.compile(rb"^[ \t]*// DUO_PLUS_BEGIN[ \t]*\n(.+?)^[ \t]*// DUO_PLUS_END[ \t]*\n", re.M | re.S)


def source(path):
    if path.suffix.lower() == ".zip":
        with ZipFile(path) as z:
            if z.namelist() != ["Solution.cpp"]:
                raise ValueError(f"{path} must contain Solution.cpp only")
            return z.read("Solution.cpp")
    return path.read_bytes().replace(b"\r\n", b"\n")


def check_sources(duo, plus):
    if sha256(duo).hexdigest() != DUO_SHA:
        raise ValueError("Duo differs from the accepted reference")
    blocks = list(INSERT.finditer(plus))
    if len(blocks) != 3 or plus.count(b"// DUO_PLUS_") != 6:
        raise ValueError("Expected three pairs of suffix markers")
    for block, anchor in zip(blocks, ANCHORS):
        if not plus.startswith(anchor, block.end()) or not block[1].strip():
            raise ValueError(f"Empty or misplaced block at byte {block.start()}")
        if re.search(rb"^\s*#\s*(define|undef|include|pragma)\b", block[1], re.M):
            raise ValueError("Suffix code must not change compilation of the rest of Duo")
    if INSERT.sub(b"", plus) != duo:
        raise ValueError("Code outside marked suffix additions differs from Duo")
    tail = b"// ---------------- Fast POSIX I/O"
    print("Recovered Duo", DUO_SHA, "I/O", sha256(plus[plus.index(tail):]).hexdigest())


def build(src, exe):
    # A logical clock keeps the original online search enabled while eliminating
    # OS scheduling jitter. These changes exist only in the compiler's stdin.
    clock = b"auto now = std::clock();"
    entry = b"int main() {"
    if src.count(clock) != 1 or src.count(entry) != 1:
        raise ValueError("Unexpected clock or entry point")
    src = src.replace(clock, b"static std::clock_t step = 0; auto now = ++step;")
    sizes = ", ".join(f"{op}(hw40::{name})" for name in ("Engine", "Controller", "Search")
                      for op in ("sizeof", "alignof"))
    layout = 'std::fprintf(stderr, "%zu %zu %zu %zu %zu %zu\\n", ' + sizes + ');'
    src = src.replace(entry, entry + b"\n    " + layout.encode("ascii"))
    command = [os.getenv("CXX", "g++"), *shlex.split(os.getenv("CXXFLAGS", "")),
               "-std=c++17", "-O2", "-x", "c++", "-", "-o", str(exe)]
    subprocess.run(command, input=src, check=True)


def streams():
    # Hold one request back and end with -1. Every reply is then online, even
    # when all currently visible graphs have drained.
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
    r = subprocess.run([exe], input=data, capture_output=True, timeout=10, check=True)
    lines = r.stdout.splitlines()
    index = 0
    for _ in range(rounds):
        count = int(lines[index])
        if count < 0 or index + count >= len(lines):
            raise ValueError("Invalid batch length")
        index += 1 + count
    if index != len(lines) or index <= rounds or len(r.stderr.split()) != 6:
        raise ValueError("Unexpected reply count, empty plan or missing type sizes")
    return r.stdout, r.stderr


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--duo", type=Path, default=HERE.parent / "duo/Solution.cpp")
    parser.add_argument("--plus", type=Path, default=HERE / "Solution.cpp")
    parser.add_argument("--behavior", action="store_true", help="compile test copies with a logical clock")
    args = parser.parse_args()
    duo, plus = source(args.duo), source(args.plus)
    check_sources(duo, plus)
    if args.behavior:
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "duo", Path(tmp) / "plus"
            build(duo, a)
            build(plus, b)
            for name, rounds, data in streams():
                expected = replay(a, data, rounds)
                if replay(b, data, rounds) != expected:
                    raise ValueError(f"{name} online replies or type sizes differ")
                print(name, rounds, "identical online rounds", sha256(expected[0]).hexdigest())


if __name__ == "__main__":
    main()
