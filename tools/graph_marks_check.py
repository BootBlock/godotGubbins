#!/usr/bin/env python3
"""Check that a person sees at each mark of the graph "Frame parts" what was long (project/bench/marks.gd).

It draws on the processor and on a desktop that no screen shows (Windows only), so it needs no graphics card. It keeps a
picture of each case in the folder that --out names.

The sample project must be staged (tools/stage_project.py) and imported first.

Usage: graph_marks_check.py --godot <Godot 4.8 binary> --out <folder> [--project <folder>]
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import hidden_desktop
import software_renderer

ROOT = Path(__file__).resolve().parents[1]
LIMIT_S = 120.0


def main(arguments: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    options = parser.parse_args(arguments)
    out = options.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    command = [options.godot, "--xr-mode", "off", "--audio-driver", "Dummy", *software_renderer.arguments(), "--path", str(options.project),
               "--script", "res://bench/marks.gd", "--", f"--out={out.as_posix()}"]
    code, output = hidden_desktop.run(command, LIMIT_S)
    print(output.strip())
    if software_renderer.NAME not in output:
        print("FAIL another card drew, or the engine named none")
        return 1
    return 0 if code == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
