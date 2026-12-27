"""Every engine that the suite or its checks start goes through GubbinsChildEngine, which gives each its whole command
line. One that is started by hand can miss an argument: without `--xr-mode off` an engine with no window waits for ever
in a message box on a machine with no headset."""

from __future__ import annotations

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
AUTHORITY = ROOT / "src/core/gubbins_child_engine.cpp"
# Only a caller that starts the engine again needs the engine's own path.
ENGINE_PATH = re.compile(r"\bget_executable_path\b|\bcreate_instance\s*\(")


def sources() -> list[Path]:
    found = [path for folder in ("src", "addons", "project") for suffix in ("*.cpp", "*.h", "*.gd")
             for path in (ROOT / folder).rglob(suffix)]
    # The staged copy of the addon.
    return [path for path in found if ROOT / "project/addons" not in path.parents]


class ChildEngines(unittest.TestCase):
    def test_one_place_starts_an_engine(self) -> None:
        starters = [path for path in sources() if ENGINE_PATH.search(path.read_text(encoding="utf-8"))]
        self.assertEqual(starters, [AUTHORITY])


if __name__ == "__main__":
    unittest.main()
