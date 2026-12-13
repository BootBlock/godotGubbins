"""Tests of tools/redline_ab.py's statistics and verdict. The regressions they catch: an interval built with the wrong
spread or the wrong t (too narrow, so noise passes as a cost or a real cost hides), a difference taken the wrong way
round, and a verdict that passes a cost the board's own time does not explain, or fails one it does."""

from __future__ import annotations

import math
import statistics
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import redline_ab  # noqa: E402


class DifferenceTests(unittest.TestCase):
    def test_equal_spreads_match_the_textbook_interval(self) -> None:
        base = [10.0, 10.2, 9.8, 10.1, 9.9]
        other = [10.5, 10.7, 10.3, 10.6, 10.4]
        change, half_width = redline_ab.difference(base, other)
        self.assertAlmostEqual(change, 0.5)
        # Equal sizes and spreads: Welch's degrees of freedom are 2(n - 1) = 8, so t = 2.306.
        spread = math.sqrt(statistics.variance(base) / 5 + statistics.variance(other) / 5)
        self.assertAlmostEqual(half_width, 2.306 * spread, places=9)

    def test_the_difference_is_the_other_less_the_base(self) -> None:
        change, _ = redline_ab.difference([2.0, 2.1, 1.9], [1.0, 1.1, 0.9])
        self.assertAlmostEqual(change, -1.0)

    def test_unequal_spreads_take_fewer_degrees_of_freedom(self) -> None:
        steady = [5.0, 5.01, 4.99, 5.0, 5.0, 5.01, 4.99, 5.0]
        noisy = [5.0, 6.0, 4.0, 5.5, 4.5, 6.5, 3.5, 5.0]
        _, half_width = redline_ab.difference(steady, noisy)
        # Nearly all the spread is the noisy side's, so about n - 1 = 7 degrees: t is 2.365, not 2.145 (14 degrees).
        spread = math.sqrt(statistics.variance(steady) / 8 + statistics.variance(noisy) / 8)
        self.assertGreater(half_width, 2.3 * spread)

    def test_t_falls_to_the_normal_beyond_the_table(self) -> None:
        self.assertEqual(redline_ab.t_975(1000), 1.96)
        self.assertEqual(redline_ab.t_975(0.5), 12.706)


class VerdictTests(unittest.TestCase):
    @staticmethod
    def summary(difference: float, interval: float, self_ms: float) -> dict:
        return {"base": "none", "conditions": {
            "none": {"self_ms_mean": 0.0, "text_writes_per_second": 0.0},
            "open:0": {"work_difference_ms": difference, "interval_ms": interval, "self_ms_mean": self_ms,
                       "text_writes_per_second": 3.0},
        }}

    def test_a_cost_the_self_time_explains_passes(self) -> None:
        passed, _ = redline_ab.verdict(self.summary(0.030, 0.020, 0.025))
        self.assertTrue(passed)

    def test_a_cost_beyond_the_self_time_and_the_interval_fails(self) -> None:
        passed, lines = redline_ab.verdict(self.summary(0.200, 0.020, 0.025))
        self.assertFalse(passed)
        self.assertIn("FAIL", lines[0])

    def test_a_self_time_larger_than_the_cost_passes(self) -> None:
        passed, _ = redline_ab.verdict(self.summary(0.010, 0.005, 0.040))
        self.assertTrue(passed)


class ConditionTests(unittest.TestCase):
    def test_conditions_parse_to_bench_arguments(self) -> None:
        self.assertEqual(redline_ab.parse_condition("open:2").arguments, ["--redline=open", "--tab=2"])
        self.assertEqual(redline_ab.parse_condition("overlay").arguments, ["--redline=overlay"])
        with self.assertRaises(ValueError):
            redline_ab.parse_condition("opened")


if __name__ == "__main__":
    unittest.main()
