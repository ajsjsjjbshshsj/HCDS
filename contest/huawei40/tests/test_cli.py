"""End-to-end tests, including bidirectional flush and EOF behavior."""

import os
from pathlib import Path
import subprocess
import sys
import zipfile

import pytest

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(os.environ.get("HW40_BUILD", "build-p0")).resolve()
ARCHIVE = Path(os.environ.get("HW40_ARCHIVE", BUILD))
EXAMPLES = ROOT / "examples"
EXT = ".exe" if os.name == "nt" else ""
JUDGE = BUILD / ("hw40_judge" + EXT)
SOLVER = BUILD / ("hw40_solver" + EXT)
SUBMISSION = BUILD / ("hw40_submission" + EXT)


def run(*command, status=0):
    result = subprocess.run(command, capture_output=True, text=True, timeout=10)
    assert result.returncode == status, (command, result.stdout, result.stderr)
    return result.stdout


def live(case, target, *options, save=None, status=0):
    args = ["--save", save] if save else []
    return run(sys.executable, ROOT / "run.py", *args, JUDGE, case, target, *options,
               status=status)


def test_archive():
    with zipfile.ZipFile(ARCHIVE / "huawei40-p0.zip") as archive:
        assert archive.namelist() == ["Solution.cpp"]
        source = archive.read("Solution.cpp")
        assert source == (ARCHIVE / "Solution.cpp").read_bytes()
        assert b'#include "' not in source


@pytest.mark.parametrize("mode, cost", [("--literal", 18), ("--safe", 15)])
def test_sample_replay(tmp_path, mode, cost):
    case = EXAMPLES / "sample.in"
    path = tmp_path / "transcript.txt"
    result = live(case, SOLVER, mode, save=path)
    assert f" V={cost}\n" in result
    assert "V_literal=18 " in result and "V_safe=15 " in result
    assert "peak_memory=5 peak_concurrency=2" in result
    assert result == run(JUDGE, case, path)
    if mode == "--safe":
        assert result == live(case, SUBMISSION)


def test_deadline_conventions():
    case = EXAMPLES / "tight.in"
    result = live(case, SUBMISSION)
    assert "V_literal=NA score_vs_literal=NA" in result
    assert "V_safe=13 score_vs_safe=1." in result
    assert "INVALID score=0" in live(case, SOLVER, "--literal", status=1)


def test_relative_score():
    result = run(JUDGE, EXAMPLES / "balance.in", EXAMPLES / "balance.out")
    assert " V=7\nV_literal=13 score_vs_literal=1.461538462" in result


def test_no_lookahead_or_premature_exit(tmp_path):
    case = tmp_path / "case.in"
    case.write_text("2 1 1\n5\n0 1\n1 2 1\n1 1\n1 2 3\n5 1\n2 2 1\n2 1\n1 2 1\n")
    trace = tmp_path / "replies.txt"
    live(case, SUBMISSION, save=trace)
    assert trace.read_text().splitlines() == [
        "1", "1 1 1 1", "1", "1 2 2 1", "0", "0", "0", "2", "2 1 6 1", "2 2 8 1"
    ]


def test_long_chain_is_batched(tmp_path):
    case = tmp_path / "chain.in"
    case.write_text("1 1 1\n400\n0 1\n1 400 399\n" + "10000 " * 400 + "\n" +
                    "".join(f"{v} {v + 1} 1\n" for v in range(1, 400)))
    trace = tmp_path / "chain.out"
    assert "max_C=4000000" in live(case, SUBMISSION, save=trace)
    assert trace.read_text().splitlines()[0] == "400"


@pytest.mark.parametrize("bad", ["", "0\n", "1\n2 1 3 1\n", "1\n1 1 0 1\n",
                                  "2\n1 1 1 1\n1 1 1 1\n", "1\n1 2 2 9\n"])
def test_invalid_replies(tmp_path, bad):
    trace = tmp_path / "invalid.txt"
    trace.write_text(bad)
    assert "INVALID score=0" in run(JUDGE, EXAMPLES / "sample.in", trace, status=1)


def test_trailing_output(tmp_path):
    trace = tmp_path / "extra.txt"
    trace.write_text((EXAMPLES / "sample.out").read_text() + "0\n")
    assert "extra output" in run(JUDGE, EXAMPLES / "sample.in", trace, status=1)


def test_solver_exit_and_timeout():
    case = EXAMPLES / "sample.in"
    assert "INVALID" in live(case, sys.executable, "-c", "print('bad')", status=1)
    run(sys.executable, ROOT / "run.py", "--timeout", "0.5", JUDGE, case,
        sys.executable, "-c", "import time; time.sleep(10)", status=1)
