"""Exercise the exact P4.0 ZIP entry and the frozen accepted wire control."""

from hashlib import sha256
import subprocess
import zipfile

import pytest

from test_p2 import ARCHIVE, ROOT, binary, run
from test_wire import cases, fixture


def test_packages():
    with zipfile.ZipFile(ARCHIVE / "wire/huawei40-wire.zip") as wire:
        frozen = wire.read("Solution.cpp")
        assert sha256(frozen).hexdigest() == "999098e6f4db2e417e51bca3b564c0ab65045c0eba66ee27cabd95fdb63e62bf"
    with zipfile.ZipFile(ARCHIVE / "p4-0/huawei40-p4-0.zip") as archive:
        assert archive.namelist() == ["Solution.cpp"] and archive.testzip() is None
        source = archive.read("Solution.cpp")
        assert source == (ARCHIVE / "p4-0/Solution.cpp").read_bytes()
        for token in (b'#include "', b"HW40_P4", b"throw ", b"catch (", b"RoundBuffer", b"std::cin"):
            assert token not in source
        # The byte reader, reply writer, header and graph reader must remain
        # identical to the accepted submission.
        def interface(data):
            return data[data.index(b"bool retry_io("):data.index(b"    p.requests.reserve(p.count + 1);")]
        assert interface(frozen) == interface(source)
        assert b"P4 scheduler(p)" in source


def direct(data):
    return subprocess.run([binary("p4_submission")], input=data, capture_output=True, timeout=4)


@pytest.mark.parametrize("name,data", cases())
def test_wire_acceptance(name, data):
    proc = direct(data)
    assert proc.returncode == 0 and not proc.stderr
    if name in ("empty", "zero", "sentinel"):
        assert not proc.stdout
        return
    lines = proc.stdout.splitlines()
    assert len(lines) == int(lines[0]) + 1
    tick = int(data.splitlines()[2].split()[0])
    times = list(map(int, data.splitlines()[4].split()))
    assert len(times) == int(lines[0])
    for v, (line, d) in enumerate(zip(lines[1:], times), 1):
        job, node, start, gpu = map(int, line.split())
        assert (job, node, start) == (1, v, tick + 1)
        assert 0 < gpu <= len(data.splitlines()[1].split())
        tick += d


@pytest.mark.parametrize("example", ["sample", "fork_late", "regression", "p3/join", "p3/copy"])
def test_same_as_online(example, tmp_path):
    case = ROOT / "examples" / (example + ".in")
    first, second = tmp_path / "p3", tmp_path / "p4"
    assert run(case, "p3_submission", save=first) == run(case, "p4_submission", save=second)
    assert first.read_bytes() == second.read_bytes()


def test_cross_card_then_jump_and_serial_reservation():
    # Only the first graph can be sent to the optimizer. The second has
    # sum=6 and peak=4. Its zero-weight chain is a reservation representation.
    data = (b"2 2 1\n4 4\n0 1\n1 4 4\n1 10 10 1\n1 2 1\n1 3 1\n2 4 1\n3 4 1\n"
            b"1 0\n20 1\n2 4 3\n1 1 1 1\n1 2 2\n2 3 2\n3 4 2\n")
    proc = direct(data)
    assert proc.returncode == 0, proc.stderr
    lines = proc.stdout.splitlines()
    assert [int(lines[i]) for i in (0, 2, 5)] == [1, 2, 5]
    first = [list(map(int, lines[i].split())) for i in (1, 3, 4, 6)]
    assert sorted(x[:3] for x in first) == [[1, 1, 1], [1, 2, 2], [1, 3, 2], [1, 4, 21]]
    assert first[1][3] != first[2][3]
    tail = [list(map(int, line.split())) for line in lines[7:]]
    assert [x[:3] for x in tail] == [[2, i, 21+i] for i in range(1, 5)]
    assert len({x[3] for x in tail}) == 1


@pytest.mark.parametrize("data", [
    fixture(duration=1_073_741_823),
    fixture(limit="2147483647", slots=2_147_483_647),
    fixture(limit="1 2", tensor=2),
])
def test_guarded_arithmetic(data):
    old = subprocess.run([binary("wire_submission")], input=data, capture_output=True, check=True, timeout=4)
    proc = direct(data)
    assert proc.returncode == 0 and proc.stdout == old.stdout


@pytest.mark.parametrize("data", [
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n1 2 ",
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n2 1 1\n",
    b"1 1 1\n1\n0 1\n1 2 1\n1 1\n1 2 2\n",
    b"1 1 1\n1\n0 1\n1 1 0\n2147483648\n",
])
def test_invalid(data):
    proc = direct(data)
    assert proc.returncode != 0 and not proc.stdout and proc.stderr
