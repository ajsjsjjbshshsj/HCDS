"""Synthetic timings only. Also runnable directly with the Python standard library."""
import unittest

from stats_ext import MAIN, analyze, verify_main_intervals


def config(name, base=None, family="join", processors=8):
    return dict(case=name, group=base or name, family=family, processors=str(processors))


def sample(case, left=100, right=100, pair=("fast", "compact")):
    a, b = pair
    return [dict(case=case, a=a, b=b, process=str(p), round=str(i),
                 order="AB" if i < 5 else "BA", a_ns=str(left), b_ns=str(right))
            for p in (1, 2) for i in range(10)]


def stratum(summary, group):
    result, = [r for r in summary if r["group"] == group]
    return result


class IntervalTests(unittest.TestCase):
    def test_pair_endpoint_medians_and_strict_order_process_reversals(self):
        rounds = sample("x")
        # A/B medians are 80/100. The median of individual ratios would be 0.675.
        for r, (x, y) in zip(rounds, [(20, 100)]*5 + [(50, 200)]*5 +
                                      [(110, 100)]*5 + [(120, 75)]*5):
            r.update(a_ns=str(x), b_ns=str(y))
        (case,), summary = analyze(rounds, [config("x")])
        self.assertEqual((case["a_ns"], case["b_ns"], case["ratio"], case["delta_ns"]),
                         (80, 100, .8, -20))
        self.assertEqual((case["ab"], case["ba"], case["p1"], case["p2"]),
                         (.65, 85/137.5, 35/150, 115/87.5))
        main = stratum(summary, "join")
        self.assertEqual((main["order_flip"], main["process_flip"]), (0, 1))
        self.assertIsNone(main["ci_low"])
        self.assertEqual(main["passes"], 0)
        for r in rounds:
            r["a_ns"] = "300" if r["order"] == "AB" else "10"
        self.assertEqual(stratum(analyze(rounds, [config("x")])[1], "join")["order_flip"], 1)

    def test_cluster_members_and_separate_relative_absolute_extrema(self):
        inputs = [config(i, "one" if i in "ab" else "two") for i in "dbca"]
        rounds = sample("a", 1, 2)+sample("b", 150, 200)+sample("c")+sample("d", 110)
        _, summary = analyze(rounds, inputs)
        main = stratum(summary, "join")
        self.assertEqual((main["n"], main["n_bases"], main["better"], main["equal"], main["worse"]),
                         (4, 2, 1, 1, 2))
        self.assertEqual((main["worst_case"], main["worst_ratio"], main["worst_delta_ns"]),
                         ("a", .5, -1))
        self.assertEqual((main["worst_loss_case"], main["worst_loss_ns"]), ("b", 50))
        self.assertEqual((main["median_ratio"], main["ci_low"], main["ci_high"]), (.875, .625, 1.05))
        self.assertEqual(main["adjusted_low"], .625)
        self.assertIsNone(stratum(summary, "join_p8")["adjusted_low"])
        self.assertEqual(analyze(reversed(rounds), reversed(inputs))[1], summary)

    def test_small_guard_is_inclusive_while_adjusted_bound_is_strict(self):
        inputs = [config("small1", family="small"), config("small2", family="small"),
                  config("small3", family="small"), config("j1"), config("j2")]
        guards = sample("small1", 5, 6)+sample("small2", 20, 21)+sample("small3")
        for ratio, expected in ((110, 1), (100, 0)):
            _, summary = analyze(guards+sample("j1", ratio)+sample("j2", ratio), inputs)
            main = stratum(summary, "join")
            self.assertEqual((main["small_ok"], main["passes"]), (1, expected))
            self.assertIsNone(main["worst_loss_case"])
        _, summary = analyze(sample("small1", 4, 6)+guards[20:]+sample("j1", 110)+sample("j2", 110),
                             inputs)
        self.assertEqual(stratum(summary, "join")["passes"], 0)
        _, summary = analyze(guards+sample("j1", 110)+sample("j2", 110), inputs, confirmatory=False)
        self.assertTrue(all(r["passes"] is None and r["adjusted_low"] is None for r in summary))

    def test_public_sources_are_nested_and_families_do_not_cross_bases(self):
        inputs = [config("a", family="alpha"), config("b", family="beta")]
        _, summary = analyze(sample("a")+sample("b"), inputs)
        self.assertEqual({r["group"]: r["n_bases"] for r in summary}, {"alpha": 1, "beta": 1, "public": 2})
        with self.assertRaisesRegex(ValueError, "inconsistent family"):
            analyze([], inputs+[config("c", "a", family="beta")])
        with self.assertRaisesRegex(ValueError, "unequal number"):
            analyze([], inputs+[config("c", "a", family="alpha")])

    def test_protocol_errors_block_estimates(self):
        rounds = sample("x")
        for change in (dict(order="BA"), dict(process="3"), dict(round="10"), dict(round="1"),
                       dict(a_ns="0"), dict(case="y"), dict(status="below_resolution")):
            with self.subTest(change=change), self.assertRaises(ValueError):
                analyze([dict(rounds[0], **change)]+rounds[1:], [config("x")])
        with self.assertRaisesRegex(ValueError, "unbalanced"):
            analyze(rounds[:-1], [config("x")])
        with self.assertRaisesRegex(ValueError, "duplicate configuration"):
            analyze(rounds, [config("x")]*2)
        with self.assertRaisesRegex(ValueError, "incomplete paired design"):
            analyze(rounds, [config("x"), config("y")])

    def test_independent_interval_reconstruction_detects_tampering(self):
        inputs, rows = [], []
        for i in range(10):
            for p in (8, 16, 32):
                name = f"c{i}_{p}"
                inputs.append(config(name, str(i), processors=p))
                for j, pair in enumerate(MAIN):
                    rows.extend(sample(name, 100+i*3+p, 99+j, pair))
        _, summary = analyze(rows, inputs)
        self.assertEqual(sum(r["confirmatory"] for r in summary), 4)
        verify_main_intervals(rows, inputs, summary)
        next(r for r in summary if r["confirmatory"])["adjusted_low"] = .5
        with self.assertRaisesRegex(ValueError, "independent verification failed"):
            verify_main_intervals(rows, inputs, summary)


if __name__ == "__main__":
    unittest.main()
