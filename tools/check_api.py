#!/usr/bin/env python3
"""Fail when the pinned godot-cpp's 4.8 API file differs from the API the engine itself reports.

godot-cpp's gdextension/extension_api-4-8.json is the suite's one API authority (the build sets
GODOTCPP_API_VERSION=4.8). This check dumps the API from an official Godot 4.8 binary and
compares the two, so a pin that drifts from the released engine is caught.

Usage: check_api.py --godot <path to the Godot 4.8 binary>
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

PINNED = Path(__file__).resolve().parents[1] / "extern" / "godot-cpp" / "gdextension" / "extension_api-4-8.json"


def differences(expected: object, actual: object, where: str = "$", limit: int = 20) -> list[str]:
    """The first `limit` paths at which two JSON values differ."""
    found: list[str] = []

    def walk(a: object, b: object, path: str) -> None:
        if len(found) >= limit:
            return
        if type(a) is not type(b):
            found.append(f"{path}: type {type(a).__name__} != {type(b).__name__}")
        elif isinstance(a, dict):
            for key in sorted(set(a) | set(b)):
                if key not in a or key not in b:
                    found.append(f"{path}.{key}: only in {'the dump' if key in b else 'the pinned file'}")
                else:
                    walk(a[key], b[key], f"{path}.{key}")
        elif isinstance(a, list):
            if len(a) != len(b):
                found.append(f"{path}: {len(a)} items != {len(b)} items")
            for index, (x, y) in enumerate(zip(a, b)):
                walk(x, y, f"{path}[{index}]")
        elif a != b:
            found.append(f"{path}: {a!r} != {b!r}")

    walk(expected, actual, where)
    return found


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True, type=Path)
    options = parser.parse_args(argv)
    with tempfile.TemporaryDirectory() as folder:
        subprocess.run([str(options.godot), "--headless", "--dump-extension-api"], cwd=folder, check=True,
                       capture_output=True, timeout=300)
        dumped = json.loads((Path(folder) / "extension_api.json").read_text(encoding="utf-8"))
    pinned = json.loads(PINNED.read_text(encoding="utf-8"))
    found = differences(pinned, dumped)
    if found:
        print("The pinned godot-cpp API file differs from the engine's own dump:", file=sys.stderr)
        for line in found:
            print(f"  {line}", file=sys.stderr)
        return 1
    print(f"API matches: {PINNED.name} equals the dump of {pinned['header']['version_full_name']}.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
