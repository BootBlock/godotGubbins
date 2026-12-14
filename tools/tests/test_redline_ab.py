"""Tests of tools/redline_ab.py's statistics and verdict. The regressions they catch: an interval built with the wrong
spread or the wrong t (too narrow, so noise passes as a cost or a real cost hides), a difference taken the wrong way
round, a verdict that passes a cost the board's own time does not explain, or fails one it does, and a board that held
the render-time probe charged with the probe's cost (or the probe's own cost judged as if it were a board's); an
interval too wide to bound the cost reported as a pass; a render-time condition that held no probe; and a resumed A/B
that keeps a void or partial round."""

from __future__ import annotations

import json
import math
import statistics
import sys
import tempfile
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
            "open:0": {"against": "none", "work_difference_ms": difference, "interval_ms": interval,
                       "self_ms_mean": self_ms, "text_writes_per_second": 3.0},
        }}

    TARGET_MS = 0.05

    def test_a_cost_the_self_time_explains_passes(self) -> None:
        outcome, _ = redline_ab.verdict(self.summary(0.030, 0.020, 0.025), self.TARGET_MS)
        self.assertEqual(outcome, "passed")

    def test_a_cost_beyond_the_self_time_and_the_interval_fails(self) -> None:
        outcome, lines = redline_ab.verdict(self.summary(0.200, 0.020, 0.025), self.TARGET_MS)
        self.assertEqual(outcome, "failed")
        self.assertIn("FAIL", lines[0])

    def test_a_self_time_larger_than_the_cost_passes(self) -> None:
        outcome, _ = redline_ab.verdict(self.summary(0.010, 0.005, 0.040), self.TARGET_MS)
        self.assertEqual(outcome, "passed")

    def test_an_interval_wider_than_the_target_is_inconclusive_not_a_pass(self) -> None:
        # The difference is inside its interval, but the interval is too wide to rule out a cost the target forbids.
        outcome, lines = redline_ab.verdict(self.summary(0.060, 0.180, 0.005), self.TARGET_MS)
        self.assertEqual(outcome, "inconclusive")
        self.assertIn("bounded only", lines[-1])

    def test_a_cost_outside_a_wide_interval_still_fails(self) -> None:
        outcome, _ = redline_ab.verdict(self.summary(0.500, 0.180, 0.005), self.TARGET_MS)
        self.assertEqual(outcome, "failed")

    def test_the_probe_cost_is_reported_but_never_judged(self) -> None:
        summary = self.summary(0.010, 0.005, 0.040)
        summary["conditions"]["render-time"] = {"against": "none", "work_difference_ms": 0.300, "interval_ms": 0.010,
                                                "self_ms_mean": 0.0, "text_writes_per_second": 0.0}
        outcome, lines = redline_ab.verdict(summary, self.TARGET_MS)
        self.assertEqual(outcome, "passed")
        self.assertIn("not judged", next(line for line in lines if "render-time" in line))


class BaselineTests(unittest.TestCase):
    @staticmethod
    def condition(name: str, work: list[float], probe: bool = False) -> redline_ab.Condition:
        condition = redline_ab.parse_condition(name)
        condition.work_ms, condition.frame_ms = work, work
        condition.self_ms, condition.writes_per_second = [0.0] * len(work), [0.0] * len(work)
        condition.render_time_probe = probe
        return condition

    def test_a_board_that_held_the_probe_is_measured_against_the_probe_alone(self) -> None:
        none = self.condition("none", [1.00, 1.01, 0.99])
        probe = self.condition("render-time", [1.30, 1.31, 1.29], probe=True)
        board = self.condition("open:0", [1.32, 1.33, 1.31], probe=True)
        summary = redline_ab.summarise([none, probe, board])
        self.assertEqual(summary["conditions"]["open:0"]["against"], "render-time")
        self.assertAlmostEqual(summary["conditions"]["open:0"]["work_difference_ms"], 0.02)
        # The probe itself, and a board that never held it, are measured against none.
        self.assertEqual(summary["conditions"]["render-time"]["against"], "none")
        self.assertAlmostEqual(summary["conditions"]["render-time"]["work_difference_ms"], 0.30)

    def test_a_board_without_the_probe_is_measured_against_none(self) -> None:
        none = self.condition("none", [1.00, 1.01, 0.99])
        board = self.condition("overlay", [1.05, 1.06, 1.04])
        self.assertIs(redline_ab.baseline_of(board, [none, board]), none)

    def test_a_board_that_held_the_probe_needs_the_probe_condition(self) -> None:
        none = self.condition("none", [1.00, 1.01, 0.99])
        board = self.condition("open:0", [1.32, 1.33, 1.31], probe=True)
        with self.assertRaises(SystemExit):
            redline_ab.baseline_of(board, [none, board])


class ProbeTests(unittest.TestCase):
    def test_a_render_time_run_that_did_not_hold_the_probe_stops_the_a_b(self) -> None:
        with self.assertRaises(SystemExit):
            redline_ab.record_probe(redline_ab.parse_condition("render-time"), False)

    def test_a_condition_that_holds_the_probe_in_only_some_runs_stops_the_a_b(self) -> None:
        board = redline_ab.parse_condition("open:0")
        redline_ab.record_probe(board, True)
        with self.assertRaises(SystemExit):
            redline_ab.record_probe(board, False)

    def test_a_board_that_never_holds_the_probe_is_recorded_so(self) -> None:
        board = redline_ab.parse_condition("open:3")
        redline_ab.record_probe(board, False)
        redline_ab.record_probe(board, False)
        self.assertFalse(board.render_time_probe)


class LoadTests(unittest.TestCase):
    def test_the_busy_share_is_the_time_not_idle(self) -> None:
        self.assertAlmostEqual(redline_ab.busy_percent((100.0, 400.0), (130.0, 500.0)), 70.0)

    def test_a_missing_or_stalled_reading_gives_no_share(self) -> None:
        self.assertIsNone(redline_ab.busy_percent(None, (1.0, 2.0)))
        self.assertIsNone(redline_ab.busy_percent((1.0, 2.0), (1.0, 2.0)))

    def test_this_machine_reads_its_processor_times(self) -> None:
        times = redline_ab.cpu_times()
        self.assertIsNotNone(times)
        self.assertLessEqual(times[0], times[1])


class ResumeTests(unittest.TestCase):
    @staticmethod
    def report(work: float, ram_percent: float, cpu: float | None = None) -> dict:
        report = {"work_ms": {"mean": work}, "frame_ms": {"mean": work + 0.1},
                  "redline": {"render_time_probe": False},
                  "machine_memory": {"physical_bytes": 1000, "in_use_bytes": int(ram_percent * 10)}}
        if cpu is not None:
            report["cpu_busy_percent"] = cpu
        return report

    def write_rounds(self, out: Path, conditions: list, rounds: int) -> None:
        for index in range(1, rounds + 1):
            for condition in conditions:
                redline_ab.report_path(out, condition, index).write_text(
                    json.dumps(self.report(1.0 + index / 100.0, 60.0 + index, 50.0)), encoding="utf-8")

    def test_a_resumed_a_b_reads_the_complete_rounds_and_leaves_out_the_void_ones(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            conditions = [redline_ab.parse_condition("none"), redline_ab.parse_condition("overlay")]
            self.write_rounds(out, conditions, 4)
            load = redline_ab.Load()
            index, kept = redline_ab.resume(out, conditions, {2}, load)
            self.assertEqual((index, kept), (4, 3))
            self.assertEqual(conditions[0].work_ms, [1.01, 1.03, 1.04])
            self.assertEqual(load.ram_percent, [61.0, 61.0, 63.0, 63.0, 64.0, 64.0])
            self.assertEqual(load.cpu_percent, [50.0] * 6)

    def test_a_partial_round_is_run_again_not_kept(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            conditions = [redline_ab.parse_condition("none"), redline_ab.parse_condition("overlay")]
            self.write_rounds(out, conditions, 2)
            redline_ab.report_path(out, conditions[0], 3).write_text(json.dumps(self.report(9.0, 70.0)),
                                                                      encoding="utf-8")
            index, kept = redline_ab.resume(out, conditions, set(), redline_ab.Load())
            self.assertEqual((index, kept), (2, 2))
            self.assertNotIn(9.0, conditions[0].work_ms)


class ConditionTests(unittest.TestCase):
    def test_conditions_parse_to_bench_arguments(self) -> None:
        self.assertEqual(redline_ab.parse_condition("open:2").arguments, ["--redline=open", "--tab=2"])
        self.assertEqual(redline_ab.parse_condition("overlay").arguments, ["--redline=overlay"])
        self.assertEqual(redline_ab.parse_condition("render-time").arguments, ["--redline=render-time"])
        with self.assertRaises(ValueError):
            redline_ab.parse_condition("opened")

    def test_the_default_conditions_cover_every_tab_of_the_default_layout(self) -> None:
        layout = (redline_ab.ROOT / "addons/gubbins/layouts/full.tres").read_text(encoding="utf-8")
        tabs = layout.count('[sub_resource type="GubbinsLayoutTab"')
        names = redline_ab.DEFAULT_CONDITIONS.split(",")
        self.assertGreater(tabs, 0)
        self.assertEqual([name for name in names if name.startswith("open:")], [f"open:{tab}" for tab in range(tabs)])


if __name__ == "__main__":
    unittest.main()
