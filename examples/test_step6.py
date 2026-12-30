from pathlib import Path

import pytest

from step6 import deduplicate, verify_files


def test_split_protection_and_digest():
    rows = [{"case": case, "split": split, "payload": payload}
            for case, split, payload in [("earlier", "legacy", "1 2"), ("x", "dev", "1 3"),
                                         ("y", "holdout", "1 3"), ("z", "holdout", "3 1"),
                                         ("w", "holdout", "1 2")]]
    result = deduplicate(rows)
    assert [r["duplicate_of"] for r in result] == ["", "", "x", "", "earlier"]
    assert len(result[0]["sha256"]) == 64
    with pytest.raises(ValueError, match="case"):
        deduplicate([rows[0], rows[0]])


def test_modified_source_is_rejected(tmp_path):
    (tmp_path / "impl.cpp").write_text("example", encoding="ascii")
    with pytest.raises(ValueError, match="impl.cpp"):
        verify_files(tmp_path, {"impl.cpp": "0" * 64})
