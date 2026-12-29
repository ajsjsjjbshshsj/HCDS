"""Independent judge, P1.1 and P2 ZIP builds, all acting over real pipes."""
import os
from pathlib import Path
import subprocess
import sys
import zipfile

import pytest

from measure_p2 import inputs, ROOT

BUILD = Path(os.environ.get("HW40_BUILD", "build-p2")).resolve()
ARCHIVE = Path(os.environ.get("HW40_ARCHIVE", BUILD))
EXT = ".exe" if os.name == "nt" else ""


def binary(name):
    return BUILD / ("hw40_" + name + EXT)


def run(case, name, *options, save=None):
    cmd = [sys.executable, ROOT / "run.py"]
    if save:
        cmd.extend(["--save", save])
    cmd.extend([binary("judge"), case, binary(name), *options])
    result = subprocess.run(cmd, check=True, capture_output=True, text=True, timeout=15)
    first = result.stdout.splitlines()[0]
    assert first.startswith("VALID ")
    return int(first.split(" V=")[1])


def test_p2_archive():
    with zipfile.ZipFile(ARCHIVE / "p2/huawei40-p2.zip") as package:
        assert package.namelist() == ["Solution.cpp"]
        source = package.read("Solution.cpp")
        assert source == (ARCHIVE / "p2/Solution.cpp").read_bytes()
        assert b'#include "' not in source and b'--priority' not in source
    assert (ARCHIVE / "p1-1/huawei40-p1-1.zip").exists()


@pytest.mark.parametrize("name,values", [
    ("check_priority", [45, 29, 45, 29, 29]),
    ("check_memory", [85, 85, 43, 43, 43]),
    ("check_path", [39, 31, 39, 31, 31]),
    ("check_wait", [53, 61, 53, 61, 53]),
    ("old_regression", [42, 42, 42, 42, 42]),
    ("check_fork", [43, 43, 43, 43, 43]),
])
def test_portfolio(tmp_path, name, values):
    case = tmp_path / "case.in"
    case.write_bytes(inputs([name])[name].encode("ascii"))
    actual = [run(case, "p1_submission")]
    actual.extend(run(case, "p2", opt) for opt in ("--priority", "--paths", "--single"))
    actual.append(run(case, "p2_submission"))
    assert actual == values


def test_mixed_prefix(tmp_path):
    # Two running chains on distinct cards. When the third request arrives,
    # there are already released inputs as well as still-running consumers.
    case = tmp_path / "prefix.in"
    case.write_text("3 2 1\n4 4\n0 2\n"
                    "1 4 3\n1 1 5 1\n1 2 1\n2 3 1\n3 4 1\n"
                    "2 4 3\n1 4 1 1\n1 2 1\n2 3 1\n3 4 1\n"
                    "3 1\n3 2 1\n1 1\n1 2 1\n", encoding="ascii")
    a = tmp_path / "before"
    b = tmp_path / "after"
    old = run(case, "p1_submission", save=a)
    assert run(case, "p2_submission", "ignored", save=b) <= old
    # Rounds 0,1,2 have 2,2,1 launches. Remaining decisions are sent in round 3.
    assert a.read_bytes().splitlines()[:8] == b.read_bytes().splitlines()[:8]
    assert len(b.read_bytes().splitlines()) == 14


def test_rebuilding_is_separate_from_reservation(tmp_path):
    # Every graph has exactly one edge. Path and full bounds must be identical.
    case = tmp_path / "fifo.in"
    case.write_text("3 1 1\n3\n0 2\n1 2 1\n1 9\n1 2 1\n2 2 1\n1 1\n1 2 1\n"
                    "1 1\n3 2 1\n1 1\n1 2 1\n", encoding="ascii")
    assert run(case, "p1_submission") == 54
    assert run(case, "p2", "--rebuild") == run(case, "p2", "--paths") == 61
    assert run(case, "p2_submission") <= 54
