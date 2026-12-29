"""Tests of the Linux compile check: which files a change reaches, and that it uses the warnings of the real build. The
regressions: a file that includes a changed header through another one and is left out, and a list of warnings that is empty."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import linux_compile_check as check  # noqa: E402

TEXTS = {
    "src/a/one.h": "",
    "src/a/two.h": '#include "a/one.h"\n',
    "src/a/near.h": "",
    "src/a/far.cpp": '  # include "a/two.h"\n',
    "src/a/beside.cpp": '#include "near.h"\n',
    "src/a/apart.cpp": "#include <a/one.h>\n",
    "src/a/far_windows.cpp": '#include "a/two.h"\n',
    "tests/native/test_far.cpp": '#include "a/one.h"\n',
}


class AffectedTests(unittest.TestCase):
    def test_a_header_reaches_the_files_that_include_it_also_through_others(self) -> None:
        self.assertEqual(check.affected({"src/a/one.h"}, TEXTS), ["src/a/far.cpp", "tests/native/test_far.cpp"])

    def test_a_header_beside_the_file_is_found(self) -> None:
        self.assertEqual(check.affected({"src/a/near.h"}, TEXTS), ["src/a/beside.cpp"])

    def test_other_files_reach_nothing(self) -> None:
        self.assertEqual(check.affected({"README.md", "src/a/far_windows.cpp"}, TEXTS), [])


class WarningTests(unittest.TestCase):
    def test_the_warnings_are_those_of_the_build(self) -> None:
        warnings = check.warnings_of(check.CMAKE_WARNINGS.read_text(encoding="utf-8"))
        self.assertIn("-Werror", warnings)
        self.assertIn("-Wextra", warnings)


if __name__ == "__main__":
    unittest.main()
