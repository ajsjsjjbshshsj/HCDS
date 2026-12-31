"""The public holdout uses frozen, disjoint input groups. No solver runs here."""
import csv

import pytest

from workflows87 import PUBLIC, SOURCES, artifacts, check_groups, verify


def test_frozen_sources_and_units():
    verify()
    with (PUBLIC / "manifest.csv").open(encoding="ascii", newline="") as f:
        rows = list(csv.DictReader(f))
    assert [r["id"] for r in rows] == list(SOURCES)
    assert [int(r["tasks"]) for r in rows] == [103, 310, 178, 472, 301, 401, 501]
    assert sum(int(r["edges"]) for r in rows) == 3957
    assert sum(int(r["memory_imputed"]) for r in rows) == 1675
    assert len({r["shape_sha256"] for r in rows}) == 7
    assert all(r["split"] == "holdout" for r in rows)
    montage = (PUBLIC / "montage_2mass01.txt").read_text(encoding="ascii").splitlines()
    seismic = (PUBLIC / "seismology_300p.txt").read_text(encoding="ascii").splitlines()
    assert (montage[1], montage[104]) == ("15712 14.692", "0 7 8300160")
    assert (seismic[1], seismic[302]) == ("2201 1", "0 300 17016")


def test_altered_raw_bytes_rejected_before_conversion(tmp_path):
    first, _ = next(iter(SOURCES.values()))
    (tmp_path / first).write_bytes((PUBLIC / "upstream" / first).read_bytes() + b" ")
    with pytest.raises(ValueError, match="modified upstream"):
        artifacts(tmp_path)


def record(key, phase="holdout"):
    return dict(id=key, split=phase, source=key, source_sha256=key,
                shape_sha256=key, dag_sha256=key, name="repeated application name")


@pytest.mark.parametrize("field", ["id", "source", "source_sha256", "shape_sha256", "dag_sha256"])
@pytest.mark.parametrize("reuse", ["old", "new"])
def test_source_or_graph_reuse_rejected(field, reuse):
    old = record("old", "development")
    a, b = record("new"), record("other")
    check_groups([old], [a, b])
    b[field] = reuse
    with pytest.raises(ValueError, match=f"reused public {field}"):
        check_groups([old], [a, b])


def test_only_development_may_repeat_numbered_structure():
    old = [record("old1", "development"), dict(record("old2", "development"), shape_sha256="old1")]
    check_groups(old, [record("new")])
    with pytest.raises(ValueError, match="invalid split"):
        check_groups(old, [record("new", "development")])
