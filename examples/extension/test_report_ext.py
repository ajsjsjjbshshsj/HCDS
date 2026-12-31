"""The report is tested entirely in an isolated directory with artificial samples."""
import csv
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import report_ext
from stats_ext import analyze


def save(path, rows):
    with path.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)


class ReportTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        manifest, rows, work = [], [], []
        for i, (family, size, left, right) in enumerate([
                ("join", 8, 125, 100), ("join", 16, 120, 100),
                ("small", 8, 100, 100), ("small", 8, 125, 100),
                ("toyfamily", 8, 10, 20), ("toyfamily", 8, 900, 1200)]):
            name = "toy"+str(i)
            manifest.append(dict(case=name, group=name, family=family, processors=size, tasks=50,
                                 topology="middle"))
            for a, b in report_ext.PAIRS:
                for p in (1, 2):
                    for turn in range(10):
                        rows.append(dict(case=name, process=p, a=a, b=b, round=turn,
                                         order="BA" if turn < 5 else "AB", a_ns=left, b_ns=right))
            for method in report_ext.METHODS:
                extra = {"fast": 2, "compact": 2, "select": 1}.get(method, 0)
                work.append(dict(case=name, method=method, evaluated=35-extra, subwindow=extra,
                                 windows=4, queries=3, trial_hops=70-extra, makespan_s=27))
        save(self.base/"manifest.csv", manifest)
        self.inputs, self.rows, self.work = manifest, rows, work

    def include(self, host):
        root = self.base/"results"/host
        root.mkdir(parents=True)
        with patch("stats_ext.REPLICATES", 80):
            cases, summary = analyze(self.rows, self.inputs, confirmatory=host != "gcc")
        save(root/"work.csv", self.work)
        save(root/"cases.csv", cases)
        save(root/"summary.csv", summary)
        (root/"run.json").write_text(json.dumps(dict(host=host, cpu="Toy CPU | example")), encoding="utf-8")
        return root

    def test_partial_then_complete_reporting_and_independent_extrema(self):
        self.include("msvc")
        first = report_ext.tables(self.base)
        self.assertIn("已归档 1/3", first)
        self.assertIn("暂不判断跨环境", first)
        self.assertIn(r"Toy CPU \| example", first)
        self.assertIn("| join | 2 | 2 | 50～50 | 8、16 | middle |", first)
        self.assertIn("| join | 70 → 70 → 70 | 4 | 2 | 2 |", first)
        self.assertIn("0.5000 · `toy4` | 0.3000 · `toy5`", first)
        self.include("arm")
        self.include("gcc")
        final = report_ext.tables(self.base)
        self.assertIn("已归档 3/3", final)
        self.assertIn("两个正式环境均满足约束的配对共 4 项", final)
        self.assertEqual(final.count(" | 探索 |"), 5)
        self.assertEqual(final.count("| fast/compact |"), 3*(6+1))

    def test_incomplete_or_inconsistent_archive_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "no archived hosts"):
            report_ext.tables(self.base)
        root = self.include("msvc")
        save(root/"work.csv", self.work[:-1])
        with self.assertRaisesRegex(ValueError, "incomplete"):
            report_ext.tables(self.base)
        save(root/"work.csv", self.work)
        stats = report_ext.read(root/"summary.csv")
        stats[0]["worst_case"] = "unobserved"
        save(root/"summary.csv", stats)
        with self.assertRaisesRegex(ValueError, "inconsistent summary"):
            report_ext.tables(self.base)

    def test_cli_check_detects_stale_output_without_overwriting(self):
        self.include("gcc")
        path = self.base/"review.md"
        generated = report_ext.tables(self.base)
        with patch.object(report_ext, "tables", return_value=generated), patch.object(report_ext, "REPORT", path):
            with patch("sys.argv", ["report_ext.py"]):
                report_ext.main()
            with patch("sys.argv", ["report_ext.py", "--check"]):
                report_ext.main()
                path.write_text("stale", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "differ"):
                    report_ext.main()
                self.assertEqual(path.read_text(encoding="utf-8"), "stale")


if __name__ == "__main__":
    unittest.main()
