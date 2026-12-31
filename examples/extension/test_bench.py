"""Negative controls on invented traces and the frozen design, with no scheduler calls."""
import pytest

import bench
from compare_ext import opportunity_bin
from overlay import generate, replace


def test_all_base_groups_and_variants_locked():
    design = bench.expected()
    rows = bench.check_freeze()
    assert len(design) == 74
    assert len(rows) == len({r["input_sha256"] for r in rows}) == 206
    assert len({r["dag_sha256"] for r in rows}) == len({r["shape_sha256"] for r in rows}) == 74
    for r in rows:
        family, n, variants = design[r["group"]]
        assert (family, n) == (r["family"], int(r["tasks"]))
        variants.remove((r["topology"], int(r["processors"])))
    assert not any(x[2] for x in design.values())


@pytest.mark.parametrize("n, slack, enabled, expected", [
    (7, 2, 0, "both"), (7, 1, 0, "few_only"), (8, 1, 1, "kept"), (8, 2, 0, "loose_only")])
def test_gate_miss_partition(n, slack, enabled, expected):
    sample = dict(sub="1", tight="0", fast="1", compact="1", l="5", u=str(5+slack),
                  duration="1", gate=str(enabled), used=str(enabled), remote=str(n))
    assert opportunity_bin(sample) == expected
    with pytest.raises(ValueError, match="wrong routing"):
        opportunity_bin(dict(sample, gate=str(1-enabled)))
    with pytest.raises(ValueError, match="invalid marginal"):
        opportunity_bin(dict(sample, compact="0"))


def test_dispatch_is_private_and_requires_exact_anchor(tmp_path):
    src = bench.ROOT/"cpp/src/sp_tca_heft_scheduler.cpp"
    frozen = src.read_bytes()
    generate(tmp_path)
    assert src.read_bytes() == frozen
    assert "compact_scan(jobs" in (tmp_path/src.name).read_text(encoding="utf-8")
    with pytest.raises(ValueError, match="expected one"):
        replace("AA", "A", "B")


def test_clock_exclusion_stops_analysis(tmp_path):
    (tmp_path/"clock1.csv").write_text("process,seed,resolution_ns\n1,8806101,10\n",encoding="ascii")
    with bench.gzip.open(tmp_path/"time1.csv.gz","wt",encoding="ascii") as f:
        f.write("case,process,a,b,round,order,a_ns,b_ns\nbad,1,fast,compact,0,AB,9,21\n")
    with pytest.raises(ValueError, match="resolution"):
        bench.statistics(tmp_path, [], "msvc", False)


def test_packing_permissions_are_distinct_from_hits(tmp_path):
    from compare_ext import diagnostics
    path = tmp_path / "positions.csv"
    path.write_text("case,sub,gate,tight,u,eft\n"
                    "a,0,1,1,9,11\na,0,1,0,7,7\na,0,0,0,,8\n", encoding="ascii")
    rows = diagnostics(path, [dict(case="a", family="join", processors="16")])
    by = {row["group"]:row for row in rows}
    for name in ("all", "join", "join_p16"):
        assert [by[name][k] for k in ("feasible","ties","prepared","possible","kept")] == [3,1,2,1,0]
    assert by["join_p8"]["prepared"] == 0


def test_count_check_is_limited_to_compact_scans():
    from compare_ext import compare_work
    a = dict(case="test", method="compact", windows="8", queries="18", evaluated="24")
    b = dict(a, windows="7", queries="17")
    assert compare_work([a], [b])[0]["gcc_queries"] == "17"
    for bad in (dict(b,queries="18"), dict(b,evaluated="25"),dict(b,method="fast")):
        with pytest.raises(ValueError, match="unexpected"):
            compare_work([a], [bad])
    with pytest.raises(ValueError, match="unexpected"):
        compare_work([dict(a,method="fast")], [dict(b,method="fast")])
