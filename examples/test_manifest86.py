"""Identity, grouping and upstream checks for the Step 8.6 input ledger."""
import gzip

import pytest

import step86

GRAPH = b"""case x
rank 16
task 0 5 1
task 1 3 1
edge 0 1 6
processor 0 0 1000 100000
processor 1 1 1000 100000
nodes 2
link 0 1 16 0
link 1 0 16 0
"""
INFO = dict(tasks="2", edges="1", processors="2", work_mi="8", bytes="6",
            primary="1", seed="86001", family="join", group="example", arrival="burst")


def test_identity_uses_values_and_preserves_network_variants():
    original = step86.manifest(GRAPH, {"x": INFO})
    assert step86.manifest(GRAPH.replace(b"16", b"1.60e1").replace(b"\n", b"\r\n"),
                           {"x": INFO}) == original
    other = GRAPH.replace(b"case x", b"case y").replace(b"16 0", b"32 0")
    x, y = step86.manifest(GRAPH + other, {"x": INFO, "y": INFO})
    assert x["shape_sha256"] == y["shape_sha256"] and x["dag_sha256"] == y["dag_sha256"]
    assert x["input_sha256"] != y["input_sha256"]
    assert x["split"] == y["split"] == "development"


@pytest.mark.parametrize("before,after,message", [
    (b"16", b"16.0", "duplicate scenario"),
    (b"0 5 1", b"0 5 2", "changed DAG"),
    (b"1 6\n", b"1 7\n", "wrong graph budget"),
])
def test_no_silent_duplicates_or_drift(before, after, message):
    other = GRAPH.replace(b"case x", b"case y").replace(before, after)
    with pytest.raises(ValueError, match=message):
        step86.manifest(GRAPH + other, {"x": INFO, "y": INFO})


def test_public_direction_is_checked(tmp_path, monkeypatch):
    monkeypatch.setattr(step86, "PUBLIC", tmp_path)
    (tmp_path / "index.txt").write_text("x\n", encoding="ascii")
    (tmp_path / "x.txt").write_text("2 1\n5 1\n3 1\n1 0 6\n", encoding="ascii")
    with pytest.raises(ValueError, match="public conversion"):
        step86.manifest(GRAPH, {"x": dict(INFO, group="public_x", family="public", primary="0")})


def test_archived_network_tamper(tmp_path):
    (tmp_path / "inputs.csv").write_text("case," + ",".join(INFO) + "\nx," +
                                        ",".join(INFO.values()) + "\n", encoding="ascii")
    (tmp_path / "dag.txt").write_bytes(GRAPH)
    saved = step86.verify_manifest(tmp_path, write=True)
    archive = tmp_path / "dag.txt.gz"
    archive.write_bytes(gzip.compress(GRAPH))
    assert saved == step86.verify_manifest(tmp_path)
    archive.write_bytes(gzip.compress(GRAPH.replace(b"1000 ", b"2000 ")))
    with pytest.raises(ValueError, match="changed input manifest"):
        step86.verify_manifest(tmp_path)
