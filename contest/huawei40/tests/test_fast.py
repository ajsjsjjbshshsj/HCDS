"""The transport-only build must schedule exactly like the frozen P1.1 solver."""

import subprocess
import zipfile

import pytest

from measure_p2 import inputs
from test_p1 import ARCHIVE, binary, live


def test_fast_zip():
    with zipfile.ZipFile(ARCHIVE / "fast/huawei40-fast.zip") as bundle:
        assert bundle.namelist() == ["Solution.cpp"] and bundle.testzip() is None
        data = bundle.read("Solution.cpp")
        assert data == (ARCHIVE / "fast/Solution.cpp").read_bytes()
        for forbidden in (b'#include "', b"std::streambuf", b"std::clock", b"SearchBudget"):
            assert forbidden not in data


@pytest.mark.parametrize("case", ["old_sample", "old_fork_late", "old_regression",
                                  "check_stall", "online_03", "stress_wide"])
def test_same_turns(case, tmp_path):
    source = tmp_path / "case.in"
    source.write_bytes(inputs([case])[case].encode("ascii"))
    a, b = tmp_path / "before", tmp_path / "after"
    assert live(source, "fast_submission", save=b) == live(source, "p1_submission", save=a)
    assert b.read_bytes() == a.read_bytes()


@pytest.mark.parametrize("payload", [
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n1 2 ",           # incomplete edge
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n2 1 1\n",       # backward edge
    b"1 1 1\n1\n0 1\n1 2 0\n1 1\n",              # extra root
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n1 2 2\n",       # infeasible tensor
    b"1 1 1\n1\n0 99999999999999999999999\n",      # integer overflow
])
def test_fatal_input_before_first_reply(payload):
    p = subprocess.run([binary("fast_submission")], input=payload, capture_output=True, timeout=3)
    assert p.returncode != 0 and not p.stdout and b"hw40:" in p.stderr


def test_split_and_leading_zeros():
    # Force a decimal token across the end of the input buffer.
    prefix = b"1 1 1\n1\n"
    data = prefix + b" " * (65535 - len(prefix)) + b"0" * 22 + b"1 1\n1 2 1\n1 1\n1 2 1\n"
    p = subprocess.run([binary("fast_submission")], input=data, capture_output=True,
                       check=True, timeout=3)
    assert p.stdout.splitlines() == [b"2", b"1 1 2 1", b"1 2 3 1"]
