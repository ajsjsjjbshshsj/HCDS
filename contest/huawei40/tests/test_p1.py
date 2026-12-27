"""P1 ZIP, protocol and placement regressions across real pipes."""

import os
from pathlib import Path
import subprocess
import sys
import zipfile

import pytest

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("HW40_BUILD", "build-p1")).resolve()
ARCHIVE = Path(os.environ.get("HW40_ARCHIVE", BUILD))
SUFFIX = ".exe" if os.name == "nt" else ""


def binary(name):
    return BUILD / ("hw40_" + name + SUFFIX)


def live(case, name, *options, save=None):
    args = ["--save", save] if save else []
    run = subprocess.run(
        [sys.executable, ROOT / "run.py", *args, binary("judge"), case,
         binary(name), *options], check=True, capture_output=True, text=True, timeout=12
    )
    return int(run.stdout.splitlines()[0].split(" V=")[1])


def test_packages():
    with zipfile.ZipFile(ARCHIVE / "huawei40-p0.zip") as z:
        assert z.read("Solution.cpp") == (ARCHIVE / "Solution.cpp").read_bytes()
    with zipfile.ZipFile(ARCHIVE / "p1/huawei40-p1.zip") as z:
        assert z.namelist() == ["Solution.cpp"]
        assert z.read("Solution.cpp") == (ARCHIVE / "p1/Solution.cpp").read_bytes()
        assert b'#include "' not in z.read("Solution.cpp")


@pytest.mark.parametrize("case, p0, work, p1", [
    ("sample", 15, 15, 15), ("balance", 13, 7, 7), ("tight", 13, 13, 13),
    ("headroom", 41, 71, 41), ("partial", 48, 33, 33), ("slots", 50, 39, 39),
    ("regression", 42, 69, 42), ("fork_late", 43, 69, 69),
])
def test_controls(case, p0, work, p1, tmp_path):
    source = ROOT / "examples" / f"{case}.in"
    old = tmp_path / "old"
    new = tmp_path / "new"
    assert live(source, "submission", save=old) == p0
    assert live(source, "io_control", save=new) == p0
    assert old.read_bytes() == new.read_bytes()
    assert live(source, "p1_submission", "--work-only") == work
    assert live(source, "p1_submission") == p1


def test_exact_empty_rounds(tmp_path):
    source = tmp_path / "sparse.in"
    source.write_text("2 2 1\n5 5\n2 1\n1 2 1\n4 1\n1 2 1\n1000 1\n2 2 1\n2 1\n1 2 2\n")
    trace = tmp_path / "trace"
    live(source, "p1_submission", save=trace)
    lines = trace.read_text().splitlines()
    assert lines[:9] == ["0", "0", "1", "1 1 3 2", "0", "0", "0", "1", "1 2 7 2"]
    assert lines[9:-3] == ["0"] * 993
    assert lines[-3:] == ["2", "2 1 1001 2", "2 2 1003 2"]


def test_fragmented_input_and_eof():
    # Leave stdin open while awaiting a flushed response, then truncate the
    # next round. The CTest timeout catches buffered-read deadlocks.
    with subprocess.Popen([binary("p1_submission")], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE) as p:
        try:
            for part in [b"2 1", b" 1\r\n8\r\n0 ", b"0\r\n"]:
                p.stdin.write(part)
                p.stdin.flush()
            assert p.stdout.readline().strip() == b"0"
            out, err = p.communicate(b"1 1\n1 2 1\n3 ", timeout=5)
            assert p.returncode != 0 and not out and b"duration" in err
        finally:
            if p.poll() is None:
                p.kill()


def test_large_reply(tmp_path):
    source = tmp_path / "wide.in"
    source.write_text("64 64 128\n" + "10000 " * 64 + "\n0 64\n" +
                      "".join(f"{i} 500 499\n" + "1 " * 500 + "\n" +
                              "".join(f"1 {v} 1\n" for v in range(2, 501))
                              for i in range(1, 65)))
    trace = tmp_path / "trace"
    assert live(source, "p1_submission", save=trace) == 326
    lines = trace.read_text().splitlines()
    assert lines[0] == "32000" and len(lines) == 32001
    assert len({row.split()[-1] for row in lines[1:]}) == 64
