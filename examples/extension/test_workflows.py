"""Static source checks only. Never run the scheduler on fresh source groups here."""
import csv
from decimal import Decimal
import gzip
import shutil

import pytest

from workflows import PUBLIC, SOURCES, artifacts, check_groups, history, verify


def records():
    with (PUBLIC / "manifest.csv").open(newline="", encoding="ascii") as f:
        return list(csv.DictReader(f))


def test_pinned_family_and_unit_conversion():
    verify()
    rows = records()
    assert [r["id"] for r in rows] == (PUBLIC / "index.txt").read_text().splitlines()
    assert [(r["family"], r["runtime_system"]) for r in rows] == (
        [("cycles", "Pegasus")] * 4 + [("pypsa", "Snakemake")] * 4
    )
    assert sum(int(r["tasks"]) for r in rows) == 1189
    assert sum(int(r["edges"]) for r in rows) == 2802
    assert sum(int(r["edge_bytes"]) for r in rows) == 479911459
    assert sum(Decimal(r["total_mi"]) for r in rows) == Decimal("20262509.917")
    assert all(r["memory_imputed"] == r["tasks"] and r["max_mb"] == "1" for r in rows)
    cycles = (PUBLIC / "cycles_1l1c.txt").read_text().splitlines()
    assert cycles[1] == "12160 1"  # 12.16 s at 1,000 MI/s
    assert cycles[68:70] == ["0 1 37728", "0 2 37728"]
    power = (PUBLIC / "pypsa_n002.txt").read_text().splitlines()
    assert power[1] == "5761.548 1"
    assert power[49] == "0 6 7189071"


@pytest.mark.parametrize("field", ["id", "source", "source_sha256", "shape_sha256", "dag_sha256"])
def test_history_and_peer_reuse_rejected(field):
    prior, shapes = history()
    rows = records()
    for old in (prior[0], rows[1]):
        rows[0][field] = old[field]
        with pytest.raises(ValueError, match="reused " + field):
            check_groups(rows, prior, shapes)


def test_exclude_old_family_or_historical_numbered_shape():
    prior, shapes = history()
    row = records()[0]
    with pytest.raises(ValueError, match="family"):
        check_groups([dict(row, family=prior[0]["family"])], prior, shapes)
    with pytest.raises(ValueError, match="numbered_shape"):
        check_groups([dict(row, numbered_shape_sha256=next(iter(shapes)))], prior, shapes)


def test_raw_payload_verified_after_decompression(tmp_path):
    path, _ = next(iter(SOURCES.values()))
    target = tmp_path / (path.split("/")[-1] + ".gz")
    target.write_bytes(gzip.compress(b"{}", mtime=0))
    with pytest.raises(ValueError, match="modified upstream"):
        artifacts(tmp_path)


def test_edited_derived_dag_is_rejected(tmp_path):
    directory = shutil.copytree(PUBLIC, tmp_path / "copy")
    altered = directory / "cycles_1l1c.txt"
    altered.write_bytes(altered.read_bytes().replace(b"12160 1", b"12161 1"))
    with pytest.raises(ValueError, match="changed conversion"):
        verify(directory)
