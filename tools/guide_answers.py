"""How an example of a guide is compared with a real answer. pitwall_guides_check.py and redline_guides_check.py share it."""

from __future__ import annotations

import re
from collections.abc import Iterable

# This line in a guide stands for any lines.
ANY_LINES = re.compile(r"^\[\.\.\.\]$", re.MULTILINE)


def fits(shown: str, given: str, varies: Iterable[tuple[re.Pattern[str], str]]) -> bool:
    """Whether the answer `given` is the one that a guide shows. `varies` has what may differ, and a text that stands for it."""
    for pattern, same in varies:
        shown, given = pattern.sub(same, shown), pattern.sub(same, given)
    return re.fullmatch(".*?".join(re.escape(part) for part in ANY_LINES.split(shown)), given, re.DOTALL) is not None
