"""Regression checks for early termination. Deliberately off-spec cases stay out of scoring."""

import subprocess
from threading import Timer
import zipfile

import pytest

from measure_p2 import inputs
from test_p1 import ARCHIVE, binary, live


def fixture(kernels=2, duration=1, tensor=1, tick=0, limit="1000000", slots=1, edges=None):
    if edges is None:
        edges = [(u, u + 1, tensor) for u in range(1, kernels)]
    return (f"1 {len(limit.split())} {slots}\n{limit}\n{tick} 1\n1 {kernels} {len(edges)}\n" +
            " ".join([str(duration)] * kernels) + "\n" +
            "".join(f"{a} {b} {z}\n" for a, b, z in edges)).encode()


def cases():
    yield "sample", fixture()
    yield "exact", fixture(kernels=400, duration=10000, tensor=1, limit="399")
    yield "duration", fixture(duration=10001)
    yield "capacity", fixture(limit="2000001")
    yield "concurrency", fixture(slots=129)
    yield "order", fixture(limit="32 64")
    yield "tensor", fixture(tensor=10001)
    yield "nodes", fixture(kernels=501)
    dense = [(i, j, 1) for j in range(2, 47) for i in range(1, j - 1)]
    chain = [(i, i + 1, 1) for i in range(1, 46)]
    yield "edges", fixture(kernels=46, edges=chain + dense[:956])
    yield "time", fixture(tick=500001)
    yield "total", fixture(kernels=401, duration=10000)
    yield "peak", fixture(kernels=4, limit="2")
    yield "empty", b''
    yield "sentinel", b"1 1 1\n1\n-1 0\n"
    yield "zero", b"0 1 1\n"


def run(mode, payload):
    return subprocess.run([binary(mode + "_submission")], input=payload, timeout=4, capture_output=True)


@pytest.mark.parametrize("name,data", cases())
def test_single_field_probes(name, data):
    old = run("fast", data)
    new = run("wire", data)
    if name in ("sample", "exact"):
        assert old.returncode == 0 and old.stdout == new.stdout
    else:
        assert old.returncode != 0 and not old.stdout
    assert new.returncode == 0 and not new.stderr
    if name in ("empty", "sentinel", "zero"):
        assert not new.stdout
        return
    # These fixtures are chains (the dense graph includes every consecutive edge).
    tick = int(data.splitlines()[2].split()[0])
    durations = list(map(int, data.splitlines()[4].split()))
    lines = new.stdout.splitlines()
    assert len(lines) == 1 + len(durations) == 1 + int(lines[0])
    for v, (line, duration) in enumerate(zip(lines[1:], durations), 1):
        job, node, start, gpu = map(int, line.split())
        assert (job, node, start) == (1, v, tick + 1)
        assert 1 <= gpu <= len(data.splitlines()[1].split())
        tick += duration


def test_peak_reservation_is_held_until_last_completion():
    # Four-node chain needs 3 tensor units in total and at most 2 live.
    # Job 2 must not consume its reservation during the first three launches.
    data = (b"2 1 2\n2\n0 2\n1 4 3\n1 1 1 1\n1 2 1\n2 3 1\n3 4 1\n"
            b"2 4 3\n1 1 1 1\n1 2 1\n2 3 1\n3 4 1\n")
    result = run("wire", data)
    assert result.returncode == 0
    assert result.stdout.splitlines() == [b"8"] + [
        f"{i//4+1} {i%4+1} {i+1} 1".encode() for i in range(8)]


@pytest.mark.parametrize("capacity", [3, 4])
def test_original_fork_lifetimes(capacity):
    edges = [(1, 2, 1), (1, 3, 1), (2, 4, 1), (3, 5, 1)]
    data = fixture(kernels=5, edges=edges, limit=str(capacity), slots=2)
    result = run("wire", data)
    assert result.returncode == 0
    starts = {int(line.split()[1]): int(line.split()[2]) for line in result.stdout.splitlines()[1:]}
    assert len(starts) == 5
    assert all(starts[u] < starts[v] for u, v, _ in edges)
    # Use the original edges, including both endpoints, not the scheduling chain.
    peak = max(sum(z for u, v, z in edges if starts[u] <= t <= starts[v])
               for t in range(1, 6))
    assert peak == capacity
    if capacity == 4:
        assert starts[2] == starts[3] and run("fast", data).stdout == result.stdout
    else:
        assert starts[2] < starts[3]


def test_long_edge_stays_live():
    data = fixture(kernels=4, limit="3", edges=[(1, 2, 1), (1, 4, 2), (2, 3, 1), (3, 4, 1)])
    result = run("wire", data)
    assert result.returncode != 0 and not result.stdout


def test_first_reply_without_eof():
    with subprocess.Popen([binary("wire_submission")], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as p:
        guard = Timer(6, p.kill)
        guard.start()
        try:
            p.stdin.write(b"2 1 1\n2\n0 1\n1 2 1\n10001 1\n1 2 1\n")
            p.stdin.flush()
            assert p.stdout.readline().strip() == b"1"
            assert p.stdout.readline().strip() == b"1 1 1 1"
            p.stdin.write(b"1 1\n2 1 0\n1\n")
            p.stdin.flush()
            assert p.wait(timeout=4) == 0
            assert p.stdout.read().splitlines() == [b"2", b"2 1 10002 1", b"1 2 10003 1"]
        finally:
            guard.cancel()
            if p.poll() is None:
                p.kill()


@pytest.mark.parametrize("data", [
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n1 2 ",         # truncated
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n2 1 1\n",     # not topological
    b"1 1 1\n1\n0 1\n1 2 0\n1 1\n",            # extra root
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n1 2 2\n",     # live peak exceeds capacity
    b"1 1 1\n1\n0 1\n1 1 0\n2147483647\n",      # unsafe event timestamp
    b"1 1 1\n1\n0 1\n1 1 0\n2147483648\n",      # parser overflow
    b"1 1 1\n1\n0 1\n1 1 0\n0\n",
    b"1 1 1\n1\n0 1\n1 1 0\n1x\n",
    b"1 1 1\n1\n0 1\n1 0 0\n",
    b"1 1 1\n1\n0 1\n1 999999999 0\n",
])
def test_unsafe_fields(data):
    result = run("wire", data)
    assert result.returncode != 0 and not result.stdout and result.stderr


@pytest.mark.parametrize("case", ["old_sample", "old_fork_late", "old_regression",
                                  "check_stall", "online_03", "stress_wide", "stress_dense"])
def test_same_schedule(case, tmp_path):
    source = tmp_path / "case.in"
    source.write_bytes(inputs([case])[case].encode("ascii"))
    a, b = tmp_path / "before", tmp_path / "after"
    assert live(source, "fast_submission", save=a) == live(source, "wire_submission", save=b)
    assert a.read_bytes() == b.read_bytes()


def test_single_source():
    with zipfile.ZipFile(ARCHIVE / "wire/huawei40-wire.zip") as bundle:
        assert bundle.namelist() == ["Solution.cpp"] and bundle.testzip() is None
        data = bundle.read("Solution.cpp")
        assert data == (ARCHIVE / "wire/Solution.cpp").read_bytes()
        assert all(x not in data for x in (b'#include "', b"throw ", b"catch (", b"SearchBudget"))
