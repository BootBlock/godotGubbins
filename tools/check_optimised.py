#!/usr/bin/env python3
"""Fail when a file that a build would publish has a source that the compiler did not optimise.

A game runs the library while it is measured, so the library's own work has to be quick. The check reads the commands
that Ninja ran for each file, so it finds also a source of a library that is linked in, such as godot-cpp.

Usage: check_optimised.py --build <build folder>
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

PUBLISHED = Path("addons", "gubbins", "bin")
KINDS = {".dll", ".so", ".exe", ""}
COMPILES = re.compile(r"(?<!\S)[-/]c(?!\S)")
SOURCE = re.compile(r"[^\s\"]+\.(?:cpp|cc|c)(?![\w.])")
LEVEL = re.compile(r"(?<!\S)[-/]O(fast|[0-9dgstx])(?!\S)")
NOT_OPTIMISED = {"0", "d", "g"}


def slow_sources(commands: str) -> tuple[int, list[str]]:
    """How many sources `commands` compile, and those without optimisation. Without a level, a compiler optimises nothing."""
    # Another program can have a `-c` too, such as Python, but it names no source.
    compiles = [(source[0], line) for line in commands.splitlines() if COMPILES.search(line) and (source := SOURCE.search(line))]
    slow = []
    for source, line in compiles:
        levels = LEVEL.findall(line)
        if not levels or levels[-1] in NOT_OPTIMISED:
            slow.append(source)
    return len(compiles), slow


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", type=Path, required=True)
    build: Path = parser.parse_args().build
    files = [path for path in sorted((build / PUBLISHED).iterdir()) if path.is_file() and path.suffix in KINDS]
    if not files:
        print(f"check_optimised: {build / PUBLISHED} has no file to check.")
        return 1
    failed = False
    for path in files:
        target = path.relative_to(build).as_posix()
        commands = subprocess.run(["ninja", "-C", str(build), "-t", "commands", target], capture_output=True, text=True, check=True).stdout
        count, slow = slow_sources(commands)
        failed = failed or not count or bool(slow)
        print(f"check_optimised: {target}: {count} sources, {len(slow)} not optimised.")
        for source in slow[:10]:
            print(f"  {source}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
