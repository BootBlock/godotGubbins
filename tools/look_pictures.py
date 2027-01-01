#!/usr/bin/env python3
"""Take pictures of every view of the suite over one fixed set of data (project/bench/look.gd), to compare two looks.

Each picture is of a run of the engine of its own, several at once, on a desktop that no screen shows (Windows only), so
nobody sees a window and none takes the keyboard. The default runs are the two states (a calm game that its frame cap
holds, and one with spikes, findings and long names) in the three palettes at 100 per cent, and then both states in the
dark palette at 200 per cent and in a narrow width.

The sample project must be staged (tools/stage_project.py) and imported first.

Usage: look_pictures.py --godot <Godot 4.8 binary> --out <folder> [--project <folder>] [--jobs 2]
                        [--only <part of a run's name> ...] [--documents] [--gpu-index <n>]
With --documents it takes the pictures of docs/images instead, and replaces them there when all runs went well.

Each run prints the graphics card that drew it. --gpu-index chooses the card, by the number that Godot gives it at its
start with --verbose. The pictures need no fast card.

A run is named <state>-<scheme>, <state>-large or <state>-narrow, and its pictures are in a folder of that name. It
exits with 0 when each picture was taken without an error of the engine.
"""

from __future__ import annotations

import argparse
import re
import shutil
import sys
from concurrent.futures import ProcessPoolExecutor
from functools import partial
from pathlib import Path

import hidden_desktop

ROOT = Path(__file__).resolve().parents[1]
STATES = ("calm", "spikes")
SCHEMES = ("dark", "light", "high_contrast")
# The pictures of the documents: the run and the picture that each file is.
DOCUMENTS = ROOT / "docs" / "images"
DOCUMENT_PICTURES = {
    "redline-and-findings": ("documents-dark", "views"),
    "theme-findings": ("documents-dark", "findings"),
    "theme-findings-light": ("documents-light", "findings"),
    "theme-findings-high-contrast": ("documents-high_contrast", "findings"),
    "prompt-preview": ("documents-dark", "prompt"),
}
LIMIT_S = 60.0
ERROR = re.compile(r"ERROR|WARNING|^look: ")
CARD = re.compile(r"Using Device #\d+: (.+)")


def runs() -> dict[str, list[str]]:
    """The arguments of each run, by its name."""
    found = {f"{state}-{scheme}": [f"--state={state}", f"--scheme={scheme}"] for state in STATES for scheme in SCHEMES}
    for state in STATES:
        found[f"{state}-large"] = [f"--state={state}", "--scale=2"]
        found[f"{state}-narrow"] = [f"--state={state}", "--narrow"]
    return found


def document_runs() -> dict[str, list[str]]:
    """The arguments of each run that takes pictures of the documents, by its name."""
    return {f"documents-{scheme}": ["--state=spikes", f"--scheme={scheme}", "--documents"] for scheme in SCHEMES}


def wanted_pictures(name: str) -> set[str]:
    """The files that the run `name` must write."""
    if name.startswith("documents"):
        return {"views.png", "findings.png", "prompt.png"}
    return {"views.png", "keyboard.png", "last-row.png"} | ({"prompt.png"} if name.startswith("spikes") else set())


def take(godot: str, project: Path, out: Path, card: list[str], run: tuple[str, list[str]]) -> tuple[str, str, list[str]]:
    """Takes the pictures of `run` with the engine's arguments `card`: its name, the card that drew it, and what went wrong."""
    name, arguments = run
    folder = out / name
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("*.png"):
        old.unlink()
    command = [godot, "--xr-mode", "off", "--audio-driver", "Dummy", *card, "--path", str(project), "--script", "res://bench/look.gd",
               "--", f"--out={folder.as_posix()}", *arguments]
    code, output = hidden_desktop.run(command, LIMIT_S)
    wrong = [line for line in output.splitlines() if ERROR.search(line)]
    if code != 0:
        wrong.append("the run was ended after its limit" if code is None else f"the exit code is {code}")
    wrong += [f"{missing} was not written" for missing in sorted(wanted_pictures(name) - {file.name for file in folder.glob('*.png')})]
    drawn_by = CARD.search(output)
    return name, drawn_by[1].strip() if drawn_by else "a card that Godot did not name", wrong


def main(arguments: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--only", nargs="+", default=[""])
    parser.add_argument("--documents", action="store_true")
    parser.add_argument("--gpu-index", type=int)
    options = parser.parse_args(arguments)
    offered = document_runs() if options.documents else runs()
    chosen = [run for run in offered.items() if any(part in run[0] for part in options.only)]
    if not chosen:
        parser.error(f"no run has such a name. The runs are: {', '.join(offered)}")
    card = [] if options.gpu_index is None else ["--gpu-index", str(options.gpu_index)]
    failed = 0
    with ProcessPoolExecutor(options.jobs) as pool:
        for name, drawn_by, wrong in pool.map(partial(take, options.godot, options.project, options.out.resolve(), card), chosen):
            print(name, "FAILED" if wrong else "taken", "on", drawn_by)
            for line in wrong:
                print("   ", line)
            failed += bool(wrong)
    if options.documents and not failed:
        taken = {name for name, _ in chosen}
        for picture, (name, view) in DOCUMENT_PICTURES.items():
            if name in taken:
                shutil.copyfile(options.out / name / f"{view}.png", DOCUMENTS / f"{picture}.png")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
