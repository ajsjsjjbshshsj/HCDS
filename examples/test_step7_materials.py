"""Cross-check the displayed subgroup medians and the editable paper without Office."""
from pathlib import Path
import re
from xml.etree import ElementTree
from zipfile import ZipFile

import plot_step7


def test_last_filter_breakdown():
    stats = plot_step7.paired()
    for platform, active, same in (("msvc", 1.003, 1.004), ("gcc", 1.002, 1.015)):
        assert stats[platform, "extra"][0] == 43
        assert stats[platform, "same"][0] == 757
        assert round(stats[platform, "extra"][2], 3) == active
        assert round(stats[platform, "same"][2], 3) == same
        for group in ("extra", "same"):
            _, lower, middle, upper = stats[platform, group]
            assert lower < 1 < middle < upper


def test_docx_matches_manuscript_and_figures():
    root = Path(__file__).resolve().parents[1] / "docs" / "step7"
    manuscript = (root / "thesis.md").read_text(encoding="utf-8")
    with ZipFile(root / "thesis.docx") as package:
        body = ElementTree.fromstring(package.read("word/document.xml"))
        text = "".join(e.text or "" for e in body.iterfind(".//{*}t"))
        pictures = {package.read(name) for name in package.namelist() if name.startswith("word/media/")}
        assert pictures == {path.read_bytes() for path in (root / "figures").glob("*.png")}
    plain = re.sub(r"!\[(.+?)\]\(.+?\)", r"\1", manuscript)
    plain = re.sub(r"^(?:#+ |> )", "", plain, flags=re.M)
    plain = re.sub(r"^\|[ |\-]+\|$", "", plain, flags=re.M)
    plain = plain.replace("<!-- page -->", "").replace("**", "")
    plain = "\n".join(s.replace("|", "") if s.startswith("|") else s for s in plain.splitlines())
    assert "".join(plain.split()) == "".join(text.split())
