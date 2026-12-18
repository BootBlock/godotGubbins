"""Tests of tools/trace_check.py, the check of a capture's Chrome trace. The regressions they catch: a well-formed
trace refused (so CI fails on a good export), and each fault the check exists for passed in silence: a field the
Trace Event Format requires missing, a complete event with no duration, a counter with no value, metadata after the
events, events out of ts order, and an event that starts inside another on its thread and ends after it (while one
that ends with it, or a later one on another thread, still passes)."""

from __future__ import annotations

import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import trace_check  # noqa: E402

GOOD = {
    "displayTimeUnit": "ms",
    "otherData": {},
    "traceEvents": [
        {"name": "process_name", "ph": "M", "ts": 0, "pid": 1, "tid": 0, "args": {"name": "capture"}},
        {"name": "thread_name", "ph": "M", "ts": 0, "pid": 1, "tid": 1, "args": {"name": "Frames"}},
        {"name": "Frame", "ph": "X", "ts": 0, "dur": 16000, "pid": 1, "tid": 1},
        {"name": "Process", "ph": "X", "ts": 0, "dur": 4000, "pid": 1, "tid": 1},
        {"name": "draw_calls", "ph": "C", "ts": 0, "pid": 1, "tid": 1, "args": {"value": 12}},
        {"name": "outer", "ph": "X", "ts": 500, "dur": 9000, "pid": 1, "tid": 2},
        {"name": "inner", "ph": "X", "ts": 1000, "dur": 8500, "pid": 1, "tid": 2},
        {"name": "worker", "ph": "X", "ts": 2000, "dur": 20000, "pid": 1, "tid": 3},
        {"name": "Physics", "ph": "X", "ts": 10000, "dur": 6000, "pid": 1, "tid": 1},
        {"name": "Frame", "ph": "X", "ts": 16000, "dur": 16000, "pid": 1, "tid": 1},
    ],
}


def broken(change) -> dict:
    trace = copy.deepcopy(GOOD)
    change(trace["traceEvents"])
    return trace


class TraceCheckTests(unittest.TestCase):
    def test_a_well_formed_trace_passes(self) -> None:
        self.assertEqual(trace_check.problems(GOOD), [])

    def test_a_missing_required_field_fails(self) -> None:
        for field in trace_check.REQUIRED:
            with self.subTest(field=field):
                self.assertTrue(trace_check.problems(broken(lambda events: events[2].pop(field))))

    def test_a_complete_event_needs_a_duration(self) -> None:
        self.assertTrue(trace_check.problems(broken(lambda events: events[3].pop("dur"))))
        self.assertTrue(trace_check.problems(broken(lambda events: events[3].update(dur=-1))))

    def test_a_counter_needs_a_value(self) -> None:
        self.assertTrue(trace_check.problems(broken(lambda events: events[4].update(args={}))))
        self.assertTrue(trace_check.problems(broken(lambda events: events[4].update(args={"value": "12"}))))

    def test_metadata_comes_first(self) -> None:
        self.assertTrue(trace_check.problems(broken(lambda events: events.append(copy.deepcopy(events[0])))))

    def test_events_come_in_ts_order(self) -> None:
        self.assertTrue(trace_check.problems(broken(lambda events: events.insert(9, events.pop(5)))))

    def test_an_event_that_overruns_its_enclosing_event_fails(self) -> None:
        self.assertTrue(trace_check.problems(broken(lambda events: events[6].update(dur=9000))))

    def test_an_unknown_phase_fails(self) -> None:
        self.assertTrue(trace_check.problems(broken(lambda events: events[5].update(ph="B"))))

    def test_the_top_level_is_the_object_form(self) -> None:
        self.assertTrue(trace_check.problems(GOOD["traceEvents"]))

    def test_the_command_reads_a_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            good = Path(folder) / "good.trace.json"
            good.write_text(json.dumps(GOOD), encoding="utf-8")
            bad = Path(folder) / "bad.trace.json"
            bad.write_text(json.dumps(broken(lambda events: events[6].update(dur=9000))), encoding="utf-8")
            self.assertEqual(trace_check.main([str(good)]), 0)
            self.assertEqual(trace_check.main([str(bad)]), 1)


if __name__ == "__main__":
    unittest.main()
