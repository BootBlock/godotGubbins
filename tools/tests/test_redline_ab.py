"""Tests of tools/redline_ab.py's statistics and verdict. The regressions they catch: an interval built from the wrong
critical value (too narrow, so noise passes as a cost, or too wide), a comparison that is not paired by round (so a
drift of the load between rounds widens every interval) or not robust (so one stalled run widens every interval), a
difference taken the wrong way round, a verdict that passes a cost the board's own time does not explain, or fails one
it does, and a board that held the render-time probe charged with the probe's cost (or the probe's own cost judged as
if it were a board's); an interval too wide to bound the cost reported as a pass; a render-time condition that held no
probe; and a resumed A/B that keeps a void or partial round."""

from __future__ import annotations

import json
import random
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import redline_ab  # noqa: E402


class PairedTests(unittest.TestCase):
    def test_the_critical_values_match_the_published_table(self) -> None:
        # Two-sided 0.05 critical values of Wilcoxon's signed-rank statistic, as every table prints them.
        table = {6: 0, 7: 2, 8: 3, 9: 5, 10: 8, 11: 10, 12: 13, 15: 25, 20: 52, 25: 89, 30: 137}
        self.assertEqual({rounds: redline_ab.signed_rank_critical(rounds) for rounds in table}, table)

    def test_too_few_rounds_cannot_bound_an_interval(self) -> None:
        with self.assertRaises(ValueError):
            redline_ab.signed_rank_critical(redline_ab.MIN_ROUNDS - 1)

    def test_the_estimate_is_the_median_of_the_walsh_averages(self) -> None:
        # Walsh averages of 1, 2, 3, 4, 5, 6, 100: one wild value moves the mean to 17.3 but the estimate barely.
        result = redline_ab.paired([1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 100.0])
        self.assertAlmostEqual(result.estimate, 4.0)
        # n = 7, critical value 2: the third smallest and third largest of the 28 averages.
        self.assertAlmostEqual(result.low, 2.0)
        self.assertAlmostEqual(result.high, 52.5)

    def test_the_interval_covers_the_true_shift_95_75_times_in_100_at_12_rounds(self) -> None:
        # Given the sizes of 12 differences around the true shift, each of the 2 ** 12 sign patterns is equally likely
        # for any symmetric noise, so running every pattern gives the interval's exact coverage. The sizes 1..12 are
        # the ranks, and no Walsh average lands on the shift. The interval misses when T, the rank sum of one sign, is
        # at most the critical value at either end: with the right one, 13, that is 87 patterns an end, so it covers
        # 4096 - 2 * 87 = 3922 (0.9575); one off covers 3882 (0.9478, at 14) or 3956 (0.9658, at 12).
        shift, rounds = 0.3, 12
        covered = 0
        for signs in range(2 ** rounds):
            differences = [shift + (size if signs >> (size - 1) & 1 else -size) for size in range(1, rounds + 1)]
            result = redline_ab.paired(differences)
            covered += result.low <= shift <= result.high
        self.assertEqual(covered, 3922)


class RoundTests(unittest.TestCase):
    """A busy machine: each round's load moves every condition alike, and one run stalls. Each board costs what its
    self time shows, so the A/B must pass."""

    @staticmethod
    def conditions(rounds: int, stalled_round: int | None) -> list[redline_ab.Condition]:
        generator = random.Random(7)
        drift = [generator.uniform(-1.0, 1.0) for _ in range(rounds)]
        made = []
        for name, cost, self_ms in (("none", 0.0, 0.0), ("open:0", 0.02, 0.02), ("overlay", 0.01, 0.01)):
            condition = redline_ab.parse_condition(name)
            condition.render_time_probe = False
            for index in range(rounds):
                stall = 45.0 if name == "none" and index == stalled_round else 0.0
                # The board's cost falls in the draw; the drift falls on every part, and the stall on the process step.
                physics = 0.5 + drift[index] / 4.0
                process = 0.5 + drift[index] / 4.0 + stall
                draw = 1.0 + drift[index] / 2.0 + cost + generator.gauss(0.0, 0.004)
                for part, value in (("physics_ms", physics), ("process_ms", process), ("draw_ms", draw)):
                    condition.parts_ms[part].append(value)
                condition.work_ms.append(physics + process + draw)
                condition.frame_ms.append(physics + process + draw)
                condition.self_ms.append(self_ms)
                condition.writes_per_second.append(0.0)
            made.append(condition)
        return made

    def test_a_drift_between_rounds_cancels(self) -> None:
        summary = redline_ab.summarise(self.conditions(12, None))
        board = summary["conditions"]["open:0"]
        # The drift is +/- 1 ms a round: unpaired, no interval could be narrower than about 0.4 ms.
        self.assertLess(redline_ab.half_width(board["work_difference_ms"]), 0.01)
        self.assertLess(board["work_difference_ms"]["low"], 0.02)
        self.assertGreater(board["work_difference_ms"]["high"], 0.02)

    def test_a_stalled_run_in_one_round_widens_no_interval(self) -> None:
        summary = redline_ab.summarise(self.conditions(12, stalled_round=4))
        for name in ("open:0", "overlay"):
            entry = summary["conditions"][name]
            self.assertLess(redline_ab.half_width(entry["work_difference_ms"]), 0.01, name)
            self.assertLess(redline_ab.half_width(entry["unexplained_ms"]), 0.01, name)
        outcome, _ = redline_ab.verdict(summary, 0.05)
        self.assertEqual(outcome, "passed")

    def test_the_unexplained_work_is_the_difference_less_the_self_time(self) -> None:
        summary = redline_ab.summarise(self.conditions(12, None))
        board = summary["conditions"]["open:0"]
        self.assertAlmostEqual(board["unexplained_ms"]["estimate"], board["work_difference_ms"]["estimate"] - 0.02,
                               places=9)

    def test_the_split_puts_a_cost_in_the_part_it_fell_in(self) -> None:
        summary = redline_ab.summarise(self.conditions(12, stalled_round=4))
        split = summary["conditions"]["open:0"]["parts_difference_ms"]
        self.assertAlmostEqual(split["draw_ms"]["estimate"], 0.02, delta=0.005)
        self.assertAlmostEqual(split["process_ms"]["estimate"], 0.0, delta=0.001)
        self.assertAlmostEqual(split["physics_ms"]["estimate"], 0.0, delta=0.001)

    def test_rounds_of_unequal_count_are_refused(self) -> None:
        none, board, _ = self.conditions(8, None)
        board.work_ms.pop()
        with self.assertRaises(ValueError):
            redline_ab.round_differences(board, none)


class VerdictTests(unittest.TestCase):
    TARGET_MS = 0.05

    @staticmethod
    def interval(estimate: float, half: float) -> dict:
        return {"estimate": estimate, "low": estimate - half, "high": estimate + half}

    def entry(self, difference: float, half: float, self_ms: float) -> dict:
        return {"against": "none", "work_difference_ms": self.interval(difference, half),
                "unexplained_ms": self.interval(difference - self_ms, half),
                "parts_difference_ms": {part: self.interval(0.0, half) for part in redline_ab.WORK_PARTS},
                "self_ms_mean": self_ms, "text_writes_per_second": 3.0}

    def summary(self, difference: float, half: float, self_ms: float) -> dict:
        return {"base": "none", "conditions": {
            "none": {"self_ms_mean": 0.0, "text_writes_per_second": 0.0},
            "open:0": self.entry(difference, half, self_ms),
        }}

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
        # The unexplained interval holds zero, but it is too wide to rule out a cost the target forbids.
        outcome, lines = redline_ab.verdict(self.summary(0.060, 0.180, 0.005), self.TARGET_MS)
        self.assertEqual(outcome, "inconclusive")
        self.assertIn("bounded only", lines[-1])

    def test_a_cost_outside_a_wide_interval_still_fails(self) -> None:
        outcome, _ = redline_ab.verdict(self.summary(0.500, 0.180, 0.005), self.TARGET_MS)
        self.assertEqual(outcome, "failed")

    def test_the_probe_cost_is_reported_but_never_judged(self) -> None:
        summary = self.summary(0.010, 0.005, 0.040)
        summary["conditions"]["render-time"] = self.entry(0.300, 0.010, 0.0)
        outcome, lines = redline_ab.verdict(summary, self.TARGET_MS)
        self.assertEqual(outcome, "passed")
        self.assertIn("not judged", next(line for line in lines if "render-time" in line))


class BaselineTests(unittest.TestCase):
    @staticmethod
    def condition(name: str, work: list[float], probe: bool = False) -> redline_ab.Condition:
        condition = redline_ab.parse_condition(name)
        condition.work_ms, condition.frame_ms = work, work
        condition.self_ms, condition.writes_per_second = [0.0] * len(work), [0.0] * len(work)
        condition.parts_ms = {part: list(work) for part in redline_ab.WORK_PARTS}
        condition.render_time_probe = probe
        return condition

    def test_a_board_that_held_the_probe_is_measured_against_the_probe_alone(self) -> None:
        # Six rounds, the fewest that bound an interval.
        none = self.condition("none", [1.00, 1.01, 0.99, 1.02, 0.98, 1.00])
        probe = self.condition("render-time", [1.30, 1.31, 1.29, 1.32, 1.28, 1.30], probe=True)
        board = self.condition("open:0", [1.32, 1.33, 1.31, 1.34, 1.30, 1.32], probe=True)
        summary = redline_ab.summarise([none, probe, board])
        self.assertEqual(summary["conditions"]["open:0"]["against"], "render-time")
        self.assertAlmostEqual(summary["conditions"]["open:0"]["work_difference_ms"]["estimate"], 0.02)
        # The probe itself, and a board that never held it, are measured against none.
        self.assertEqual(summary["conditions"]["render-time"]["against"], "none")
        self.assertAlmostEqual(summary["conditions"]["render-time"]["work_difference_ms"]["estimate"], 0.30)

    def test_the_diagnosis_is_charged_with_the_probe_it_holds(self) -> None:
        none = self.condition("none", [1.00, 1.01, 0.99])
        probe = self.condition("render-time", [1.30, 1.31, 1.29], probe=True)
        diagnosis = self.condition("diagnosis", [1.31, 1.32, 1.30], probe=True)
        self.assertIs(redline_ab.baseline_of(diagnosis, [none, probe, diagnosis]), none)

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
                  **{part: {"mean": work / 3.0} for part in redline_ab.WORK_PARTS},
                  "redline": {"render_time_probe": False},
                  "machine_memory": {"physical_bytes": 1000, "physical_free_bytes": 1000 - int(ram_percent * 10)}}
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
