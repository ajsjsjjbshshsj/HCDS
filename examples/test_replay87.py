"""Hand-built two senders, two shared links, one receiver. No holdout files."""
import gzip

import pytest

from check_replay87 import verify_replay


GRAPH = """case tiny
rank 1
task 0 1 1
task 1 1 1
task 2 1 2
edge 0 2 1
edge 1 2 1
processor 0 0 1 1
processor 1 0 1 1
processor 2 2 0.5 2
nodes 3
link 0 0 1 1 0
link 1 1 2 1 0
"""

TRACE = """case tiny
size 3 3 7 2 2
plan 0 0 4 0 0 1
trial 0 0 0 0 1
trial 0 1 0 0 1
trial 0 2 0 0 2
plan 1 1 4 0 0 1
trial 1 0 0 1 2
trial 1 1 0 0 1
trial 1 2 0 0 2
plan 2 2 2 4 4 6
trial 2 2 4 4 6
slot 0 1 0
slot 1 1 1
slot 2 1 2
predicted 6
reserve 0 0 2 0 1 2 0 1 2
hop 0 0 1 2 0 -
hop 1 1 2 3 0 -
reserve 1 1 2 0 1 2 0 1 2
hop 0 0 2 3 1 -
hop 1 1 3 4 0 -
task 0 0 1 completed 0 0 1
task 1 1 1 completed 0 0 1
task 2 2 2 completed 4 4 6
transfer 0 0 2 0 1 2 0 1 2
hop 0 0 1 2 0 0
hop 1 1 2 3 0 0
transfer 1 1 2 0 1 2 0 1 2
hop 0 0 2 3 1 0
hop 1 1 3 4 0 0
totals 4 4 1
end 6
"""
INFO = dict(tasks="3", processors="3", edges="2", shared_edges="2",
            queued_hops="1", makespan_s="6", wait_s="1")


def check(directory, trace=TRACE, graph=GRAPH, info=INFO, packed=False):
    suffix = ".txt.gz" if packed else ".txt"
    for key, value in (("dag", graph), ("replay", trace)):
        data = value.encode("ascii")
        (directory / (key + suffix)).write_bytes(gzip.compress(data) if packed else data)
    verify_replay(directory / ("replay" + suffix), {"tiny": info})


@pytest.mark.parametrize("packed", [False, True])
def test_archive(tmp_path, packed):
    check(tmp_path, packed=packed)


@pytest.mark.parametrize("before,after", [
    ("case tiny", "case foreign"),
    ("size 3 3 7", "size 3 3 6"),
    ("plan 0 0", "plan 0 1"),  # earliest finish tie
    ("trial 0 1 0 0 1\n", ""),
    ("slot 1 1 1", "slot 1 1 0"),
    ("predicted 6", "predicted 5"),
    ("reserve 0 0", "reserve 0 1"),
    ("hop 1 1 2 3 0 -", "hop 1 0 2 3 0 -"),
    ("task 2 2 2 completed 4", "task 2 2 2 completed 3"),
    ("task 2 2 2 completed", "task 2 2 2 waiting"),
    ("transfer 1 1 2 0 1", "transfer 1 1 2 0 2"),
    ("hop 0 0 2 3 1 0", "hop 0 0 2 3 0 0"),
    ("hop 1 1 3 4 0 0", "hop 1 1 3 4 0 1"),
    ("totals 4 4 1", "totals 4 4.000000000000001 1"),
    ("end 6", "end nan"),
    ("end 6\n", ""),
    ("end 6", "end 6\nextra"),
])
def test_corrupted_trace(tmp_path, before, after):
    assert before in TRACE
    with pytest.raises(ValueError):
        check(tmp_path, TRACE.replace(before, after, 1))


def test_cross_checks(tmp_path):
    with pytest.raises(ValueError, match="duplicate"):
        check(tmp_path, TRACE + TRACE, GRAPH + GRAPH)
    with pytest.raises(ValueError, match="hop timing"):
        check(tmp_path, graph=GRAPH.replace("link 0 0 1 1", "link 0 0 1 2"))
    for field in ("makespan_s", "wait_s", "shared_edges", "queued_hops"):
        with pytest.raises(ValueError):
            check(tmp_path, info=dict(INFO, **{field: "0"}))
