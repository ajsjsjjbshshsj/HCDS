"""P3 archive, separate stages and committed prefixes over live pipes."""

from pathlib import Path
import zipfile

import pytest

from test_p2 import ARCHIVE, ROOT, run
from measure_p2 import inputs


def test_p3_package():
    with zipfile.ZipFile(ARCHIVE / 'p3/huawei40-p3.zip') as package:
        assert package.namelist() == ['Solution.cpp']
        src = package.read('Solution.cpp')
        assert src == (ARCHIVE / 'p3/Solution.cpp').read_bytes()
        assert b'#include "' not in src and b'--dynamic' not in src
    assert (ARCHIVE / 'p2/huawei40-p2.zip').exists()


@pytest.mark.parametrize('name,expected', [
    ('check_fork', (43, 23, 23, 23, 23)),
    ('check_join', (45, 45, 25, 25, 25)),
    ('check_stall', (19, 19, 19, 16, 16)),
])
def test_stages(tmp_path, name, expected):
    case = tmp_path / 'case.in'
    case.write_bytes(inputs([name])[name].encode('ascii'))
    values = [run(case, 'p2_submission')]
    values.extend(run(case, 'p3', opt) for opt in ('--leaves', '--split', '--dynamic'))
    values.append(run(case, 'p3_submission', '0'))
    assert tuple(values) == expected


def launches(path: Path):
    lines = iter(path.read_text(encoding='ascii').splitlines())
    for tick, count in enumerate(lines):
        for _ in range(int(count)):
            yield (tick, *map(int, next(lines).split()))


def test_source_freed_one_tick_after_copy(tmp_path):
    case = ROOT / 'examples/p3/copy.in'
    assert run(case, 'p3', '--split') == 51
    saved = tmp_path / 'reply'
    assert run(case, 'p3_submission', save=saved) == 31
    first = {v: (s, g) for tick, req, v, s, g in launches(saved) if req == 1}
    # GPU 2 holds 5/5. Copying three units to GPU 1 at S=3 cannot
    # pay for node 3's output until S=4, even though GPU 2 has a slot.
    assert first[1] == (1, 2)
    assert first[2] == (3, 1)
    assert first[3] == (4, 2)


@pytest.mark.parametrize('name,value', [('fork_late', 43), ('regression', 42)])
def test_online_headroom(tmp_path, name, value):
    # The future request needs the full capacity of GPU 1. Both small roots
    # should start on GPU 2 without announcing any speculative suffix.
    saved = tmp_path / 'reply'
    assert run(ROOT / f'examples/{name}.in', 'p3_submission', save=saved) == value
    assert [l for l in launches(saved) if l[0] == 0] == [(0, 1, 1, 1, 2), (0, 2, 1, 1, 2)]


def test_cross_gpu_prefix_while_consumers_run(tmp_path):
    # At t=4 both branches are running, including a cross-card reader.
    # Its source has already been returned, its destination has not.
    case = tmp_path / 'prefix.in'
    example = (ROOT / 'examples/p3/copy.in').read_text(encoding='ascii')
    case.write_text('3' + example[1:] + '4 1\n3 2 1\n1 1\n1 2 6\n', encoding='ascii')
    saved = tmp_path / 'reply'
    run(case, 'p3_submission', save=saved)
    partial = [l for l in launches(saved) if l[0] < 4 and l[1] == 1]
    assert partial == [(0, 1, 1, 1, 2), (2, 1, 2, 3, 1), (3, 1, 3, 4, 2)]
