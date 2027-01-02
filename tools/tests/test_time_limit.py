"""The time limit of a program that may draw. The regressions they catch: a tool that ends such a program from outside, or
says that it ended; a limit that the program's own children do not get; and a later limit that replaces an earlier one."""

from __future__ import annotations

import os
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import time_limit  # noqa: E402

RUNNERS = [time_limit.run]
if os.name == "nt":
    import hidden_desktop  # noqa: E402
    RUNNERS.append(hidden_desktop.run)

# Goes on after its limit until the file is there, and then leaves another one.
LATE = """import pathlib, sys, time
print("begun", flush=True)
until = time.monotonic() + 30
while not pathlib.Path(sys.argv[1]).exists() and time.monotonic() < until:
    time.sleep(0.02)
pathlib.Path(sys.argv[2]).touch()
"""


class TimeLimitTests(unittest.TestCase):
    def test_a_program_after_its_limit_is_named_and_goes_on(self) -> None:
        for run in RUNNERS:
            with self.subTest(run.__module__), tempfile.TemporaryDirectory() as folder, mock.patch.object(time_limit, "MARGIN_S", 1.0):
                let_go, ended = Path(folder, "let-go"), Path(folder, "ended")
                code, output = run([sys.executable, "-c", LATE, str(let_go), str(ended)], 0.5)
                self.assertIsNone(code)
                self.assertRegex(output, r"(?s)^begun.*\nProcess \d+ still runs, 1 s after its limit of 0.5 s\. Nothing stopped it\.")
                # Only one that nobody ended can still do this.
                let_go.touch()
                deadline = time.monotonic() + 20
                while not ended.exists() and time.monotonic() < deadline:
                    time.sleep(0.02)
                self.assertTrue(ended.exists())

    def test_a_program_gets_the_limit_and_gives_its_code_and_output(self) -> None:
        show = f"import os; print(os.environ['{time_limit.VARIABLE}']); raise SystemExit(3)"
        for run in RUNNERS:
            with self.subTest(run.__module__):
                before = time.time()
                code, output = run([sys.executable, "-c", show], 50)
                self.assertEqual(code, 3)
                self.assertTrue(before + 50 <= float(output) <= time.time() + 50, output)

    def test_an_earlier_limit_stays(self) -> None:
        with mock.patch.dict(os.environ, {time_limit.VARIABLE: "1000.5"}):
            self.assertEqual(time_limit.environment(50)[time_limit.VARIABLE], "1000.5")


if __name__ == "__main__":
    unittest.main()
