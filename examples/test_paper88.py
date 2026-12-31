"""Check scientific invariants and isolation of the review files without a TeX install."""
import io
import json
import re
import struct
import zipfile

import pytest

import paper88 as paper


def test_witness_preserves_smaller_id_tie():
    rows = paper.example_data()
    for case, demand, winner in (("local_overload", 4, 4), ("local_tie", 3, 3)):
        hops = [r for r in rows if r["case"] == case]
        assert sum(r["end"] - r["start"] for r in hops if r["release"] >= 7) == demand
        assert max(r["end"] for r in hops) + 2 == hops[0]["eft"]
        assert {r["winner"] for r in hops} == {winner}


def test_primary_points_reproduce_both_directions():
    rows = paper.scatter_data()
    for build, slower, other in (("msvc", 72, 33), ("gcc", 77, 37)):
        part = [r for r in rows if r["build"] == build]
        assert len(part) == 120 and len({r["base"] for r in part}) == 40
        assert sum(bool(r["added"]) for r in part) == 78
        assert sum(r["added"] for r in part) == 380
        assert sum(float(r["ratio"]) < 1 for r in part if r["added"]) == slower
        assert sum(float(r["ratio"]) < 1 for r in part if not r["added"]) == other


def test_reference_validation_and_abstract():
    source = (paper.ROOT / "paper.tex").read_text(encoding="utf-8")
    abstract = source.split(r"\textbf{Abstract.}")[1].split(r"\smallskip")[0]
    assert 1 <= len(abstract.split()) <= 200
    entries = json.loads((paper.ROOT / "references.json").read_text(encoding="utf-8"))
    assert len(entries) == len(set(r["key"] for r in entries)) == 11
    assert paper.references(entries, source) == (paper.ROOT / "sources.tex").read_text(encoding="utf-8")
    with pytest.raises(ValueError, match="coverage"):
        paper.references(entries, source+r"\cite{UNKNOWN}")
    with pytest.raises(ValueError, match="coverage"):
        paper.references(entries[::-1], source)


def test_duplicate_contrast_stops_table_build():
    row = dict(build="gcc", group="target", a="lower", b="fast")
    with pytest.raises(ValueError, match="duplicate"):
        paper.comparison_index([row, row])


def test_review_artifacts_are_self_contained_and_separate(tmp_path):
    paper.package(tmp_path)
    with zipfile.ZipFile(tmp_path / "HCDS-Step88-review.zip") as bundle:
        assert bundle.testzip() is None
        assert bundle.read("paper.pdf").startswith(b"%PDF")
        with zipfile.ZipFile(io.BytesIO(bundle.read("manuscript.zip"))) as tex:
            source = tex.read("paper.tex").decode()
            inputs = re.findall(r"\\(?:tablefile |input\{)(\w+\.tex)", source)
            figures = re.findall(r"\\includegraphics\[.*?\]\{(.*?)\}", source)
            assert len(inputs) == 4 and len(figures) == 3
            assert set(tex.namelist()) == {"paper.tex", *inputs, *figures}
        with zipfile.ZipFile(io.BytesIO(bundle.read("figures.zip"))) as images:
            assert len(images.namelist()) == 3
            for name in images.namelist():
                png = images.read(name)
                i = png.index(b"pHYs")+4
                x_ppm, y_ppm, unit = struct.unpack(">IIB", png[i:i+9])
                assert unit == 1 and round(x_ppm*.0254) == round(y_ppm*.0254) == 600
        with zipfile.ZipFile(io.BytesIO(bundle.read("supplement.zip"))) as supplement:
            assert len([s for s in supplement.namelist() if s.endswith(".csv")]) == 7
            assert not any("author_form" in s or "cover_letter" in s for s in supplement.namelist())
