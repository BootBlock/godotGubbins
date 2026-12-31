#!/usr/bin/env python3
"""Take pictures of every view of the suite over one fixed set of data (project/bench/look.gd), to compare two looks.

Each picture is of a run of the engine of its own, several at once, on a desktop that no screen shows (Windows only), so
nobody sees a window and none takes the keyboard. The default runs are the two states (a calm game that its frame cap
holds, and one with spikes, findings and long names) in the three palettes at 100 per cent, and then both states in the
dark palette at 200 per cent and in a narrow width.

The sample project must be staged (tools/stage_project.py) and imported first.

Usage: look_pictures.py --godot <Godot 4.8 binary> --out <folder> [--project <folder>] [--jobs 2]
                        [--only <part of a run's name> ...] [--tab <index of the panel's tab>]
A run is named <state>-<scheme>, <state>-large or <state>-narrow, and its pictures are in a folder of that name. It
exits with 0 when each picture was taken without an error of the engine.
"""

from __future__ import annotations

import argparse
import re
import sys
from concurrent.futures import ProcessPoolExecutor
from functools import partial
from pathlib import Path

import hidden_desktop

ROOT = Path(__file__).resolve().parents[1]
STATES = ("calm", "spikes")
SCHEMES = ("dark", "light", "high_contrast")
LIMIT_S = 60.0
ERROR = re.compile(r"ERROR|WARNING|^look: ")


def runs() -> dict[str, list[str]]:
    """The arguments of each run, by its name."""
    found = {f"{state}-{scheme}": [f"--state={state}", f"--scheme={scheme}"] for state in STATES for scheme in SCHEMES}
    for state in STATES:
        found[f"{state}-large"] = [f"--state={state}", "--scale=2"]
        found[f"{state}-narrow"] = [f"--state={state}", "--narrow"]
    return found


def take(godot: str, project: Path, out: Path, tab: int, run: tuple[str, list[str]]) -> tuple[str, list[str]]:
    """Takes the pictures of `run`: its name, and what went wrong."""
    name, arguments = run
    folder = out / name
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("*.png"):
        old.unlink()
    command = [godot, "--xr-mode", "off", "--audio-driver", "Dummy", "--path", str(project), "--script", "res://bench/look.gd",
               "--", f"--out={folder.as_posix()}", f"--tab={tab}", *arguments]
    code, output = hidden_desktop.run(command, LIMIT_S)
    wrong = [line for line in output.splitlines() if ERROR.search(line)]
    if code != 0:
        wrong.append("the run was ended after its limit" if code is None else f"the exit code is {code}")
    wanted = {"views.png", "prompt.png"} if name.startswith("spikes") else {"views.png"}
    wrong += [f"{missing} was not written" for missing in sorted(wanted - {file.name for file in folder.glob('*.png')})]
    return name, wrong


def main(arguments: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--only", nargs="+", default=[""])
    parser.add_argument("--tab", type=int, default=0)
    options = parser.parse_args(arguments)
    chosen = [run for run in runs().items() if any(part in run[0] for part in options.only)]
    if not chosen:
        parser.error(f"no run has such a name. The runs are: {', '.join(runs())}")
    failed = 0
    with ProcessPoolExecutor(options.jobs) as pool:
        for name, wrong in pool.map(partial(take, options.godot, options.project, options.out.resolve(), options.tab), chosen):
            print(name, "FAILED" if wrong else "taken")
            for line in wrong:
                print("   ", line)
            failed += bool(wrong)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
