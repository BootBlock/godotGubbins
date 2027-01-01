"""Tests of the optimisation check: the commands of each compiler, with and without optimisation."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import check_optimised  # noqa: E402

LINK = "cl.exe /nologo /O2 a.obj b.obj /link /out:gubbins.dll\n"


class Commands(unittest.TestCase):
    def slow(self, *commands: str) -> list[str]:
        count, slow = check_optimised.slow_sources("\n".join(commands) + "\n" + LINK)
        self.assertEqual(count, len(commands))
        return slow

    def test_a_debug_build_is_found(self) -> None:
        self.assertEqual(self.slow("cl.exe /Zi /Ob0 /Od /RTC1 -MT /Foa.obj /c src/a.cpp"), ["src/a.cpp"])
        self.assertEqual(self.slow("g++ -g -std=gnu++20 -o a.o -c src/a.cpp"), ["src/a.cpp"])

    def test_a_release_build_passes(self) -> None:
        self.assertEqual(self.slow("ccache cl.exe /O2 /Ob2 /DNDEBUG /Foa.obj -c src/a.cpp", "g++ -O3 -DNDEBUG -o a.o -c src/b.cpp"), [])

    def test_the_last_level_decides(self) -> None:
        self.assertEqual(self.slow("g++ -O3 -O0 -o a.o -c src/a.cpp", "g++ -O0 -O2 -o b.o -c src/b.cpp"), ["src/a.cpp"])

    def test_one_slow_source_among_others_is_found(self) -> None:
        self.assertEqual(self.slow("g++ -O3 -o a.o -c src/a.cpp", "g++ -o b.o -c extern/b.c"), ["extern/b.c"])

    def test_another_program_is_no_compiler(self) -> None:
        self.assertEqual(check_optimised.slow_sources('python -c "from binding_generator import generate_bindings"'), (0, []))


if __name__ == "__main__":
    unittest.main()
