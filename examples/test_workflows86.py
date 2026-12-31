"""Step 8.6 regression tests for documented WfFormat 1.6 conversions."""
import csv
from io import StringIO

import pytest

from workflows86 import PUBLIC, SOURCES, artifacts, convert


def small():
    # Deliberately use a non-topological input order and a different execution order.
    def task(key, before, after, inputs, outputs):
        return dict(id=key, parents=before, children=after, inputFiles=inputs, outputFiles=outputs)

    spec = dict(tasks=[task("sink", ["src", "mid"], [], ["a", "b", "outside"], []),
                       task("src", [], ["sink", "mid"], [], ["a", "b"]),
                       task("mid", ["src"], ["sink"], ["a"], [])],
                files=[dict(id="a", sizeInBytes=13), dict(id="b", sizeInBytes=7),
                       dict(id="outside", sizeInBytes=100)])
    exe = dict(tasks=[dict(id="mid", runtimeInSeconds=3),
                      dict(id="sink", runtimeInSeconds=0.125, memoryInBytes=1_250_000),
                      dict(id="src", runtimeInSeconds=2)])
    return dict(schemaVersion="1.6", workflow=dict(specification=spec, execution=exe))


def test_units_control_edges_shared_files_and_external_inputs():
    data, stats = convert(small())
    assert data == b"3 3\n125 1.25\n2000 1\n3000 1\n1 0 20\n1 2 13\n2 0 0\n"
    assert (stats["external_files"], stats["unique_bytes"], stats["edge_bytes"]) == (1, 20, 33)
    assert (stats["memory_imputed"], stats["zero_edges"], stats["file_deliveries"]) == (2, 1, 3)


def test_rebuild_public_development_inputs():
    result = artifacts(PUBLIC / "upstream")
    for name, content in result.items():
        assert content == (PUBLIC / name).read_bytes().replace(b"\r\n", b"\n")
    info = list(csv.DictReader(StringIO(result["manifest.csv"].decode("ascii"))))
    assert [r["id"] for r in info] == result["index.txt"].decode("ascii").splitlines() == list(SOURCES)
    assert {r["split"] for r in info} == {"development"}
    assert {r["family"] for r in info} == {"montage", "seismology"}
    assert len({r["dag_sha256"] for r in info}) == 4
    assert len({r["shape_sha256"] for r in info}) == 3
    assert [(int(r["tasks"]), int(r["edges"]), int(r["max_indegree"]), int(r["edge_bytes"]))
            for r in info] == [(58, 114, 6, 7139413893), (58, 114, 6, 549181584),
                               (101, 100, 100, 605920), (201, 200, 200, 1202624)]


def test_edited_source_is_rejected_before_parsing(tmp_path):
    name = next(iter(SOURCES.values()))[0]
    (tmp_path / name).write_bytes(b"{}")
    with pytest.raises(ValueError, match="modified upstream"):
        artifacts(tmp_path)


@pytest.mark.parametrize("change", [
    {"runtimeInSeconds": 0}, {"runtimeInSeconds": None}, {"runtimeInSeconds": float("nan")},
    {"memoryInBytes": -1}, {"memoryInBytes": 100_000_000_001}, {"memoryInBytes": True},
    {"id": "unlisted"}, {"id": "src"},
])
def test_invalid_measurement(change):
    x = small()
    x["workflow"]["execution"]["tasks"][0].update(change)
    with pytest.raises(ValueError):
        convert(x)


@pytest.mark.parametrize("change", [
    {"parents": ["src"]}, {"parents": ["src", "mid", "src"]}, {"parents": ["ghost"]},
    {"inputFiles": ["unknown"]}, {"inputFiles": ["a", "a"]}, {"outputFiles": ["a"]},
    {"id": "src"},
])
def test_invalid_definition(change):
    x = small()
    x["workflow"]["specification"]["tasks"][0].update(change)
    with pytest.raises(ValueError):
        convert(x)


def test_file_cannot_imply_a_hidden_dependency():
    x = small()
    sink, src, mid = x["workflow"]["specification"]["tasks"]
    sink["parents"] = ["mid"]
    src["children"] = ["mid"]
    with pytest.raises(ValueError, match="missing declared dependency"):
        convert(x)


def test_cycle_is_rejected_even_if_parents_and_children_agree():
    x = small()
    sink, src, mid = x["workflow"]["specification"]["tasks"]
    sink["children"].append("src")
    src["parents"].append("sink")
    with pytest.raises(ValueError, match="cycle"):
        convert(x)


@pytest.mark.parametrize("size", [-1, True, 1.5, 2**53 + 1])
def test_file_size_must_be_representable_integer_bytes(size):
    x = small()
    x["workflow"]["specification"]["files"][0]["sizeInBytes"] = size
    with pytest.raises(ValueError, match="file size"):
        convert(x)
