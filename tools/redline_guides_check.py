#!/usr/bin/env python3
"""Check the Redline guides for agents (addons/gubbins/skills/redline): each script with a file name runs, and each answer is a real one.

A block that begins with ```gdscript res://<file> or ```ini res://<file> is a file: this writes it into the sample project, and
deletes it at the end, with the baselines that the commands saved. A ```console block has commands, each a line
"$ godot <arguments>", and the output below each. This runs them in order and compares. Times, sizes, dates and folders may differ. A line [...] stands for any lines. The guides run at the
same time, and the blocks of one guide one after the other.

The regressions it catches: a script of a guide that a change of the addon breaks, or an answer that it no longer gives.
docs_check.py checks the links, the sizes and the names in the texts.

Usage: redline_guides_check.py --godot <editor binary> [--project <folder>] [--write]
--write puts the answers into the guides. An answer with [...] stays, if it is still right.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
import textwrap
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from guide_answers import ANY_LINES, fits

ROOT = Path(__file__).resolve().parent.parent
GUIDES = ROOT / "addons" / "gubbins" / "skills" / "redline" / "guides"
BLOCK = re.compile(r"^(?P<indent> *)```(?P<kind>\w+)(?P<rest>[^\n]*)\n(?P<body>.*?)^(?P=indent)```$", re.MULTILINE | re.DOTALL)
COMMAND = "$ godot "
MOST_SECONDS = 150
SAVED = re.compile(r"--save-baseline=(\S+)")
BASELINES = "benchmarks/baselines"
AT_THE_SAME_TIME = 3
# What the engine prints before the script does.
BANNER = re.compile(r"^Godot Engine v[^\n]*\n+")
# In a comparison of two equal versions, noise can pass for a change now and then. The rows of `frame` are always there, and
# those of another figure only where it changed. The time of the scripts is never 0.
VARIES = ((re.compile(r"(`process` median \|) 0\.000 ms"), r"\1 nothing"),
          (re.compile(r"bound by: .*"), "bound by: …"),
          (re.compile(r"^\| `(?!frame`)[^\n]*\| (?:Faster|Slower|Higher[^|]*|Lower[^|]*) \|\n", re.MULTILINE), ""),
          (re.compile(r"^(\| `frame` \w+ \|).*$", re.MULTILINE), r"\1 …"),
          (re.compile(r"^Other figures with no change to tell: \d+\n\n", re.MULTILINE), ""),
          (re.compile(r"-?\b\d+\.\d+\b"), "…"), (re.compile(r"[+-]?\d+(\.\d+)? (B|KiB|MiB|GiB)\b"), "… bytes"),
          # A recording is so many seconds long, so its count of frames differs by a few.
          (re.compile(r"^frames: \d+$", re.MULTILINE), "frames: …"), (re.compile(r"\bin \d+ of \d+ frames\b"), "in … of … frames"),
          # The engine has other objects of its own on each system, and the reads of the memory come a frame earlier or later.
          (re.compile(r"\bof the game in \d+ s$", re.MULTILINE), "of the game in … s"), (re.compile(r"\b\d+(, \d+){5}: "), "six values: "),
          (re.compile(r"\b\d+, then \d+\b"), "…, then …"), (re.compile(r"\+\d+ a minute"), "… a minute"),
          (re.compile(r"\b\d+ calls\.$", re.MULTILINE), "… calls."),
          (re.compile(r"\b(capture|hitch)-\d{8}-\d{6}(-\d+)?"), r"\1-…"))
# A folder of this computer never goes into a guide.
FOLDER = re.compile(r"(?:[A-Za-z]:)?/[^\n]*?/app_userdata/[^/\n]+")
SHOWN_FOLDER = "<user folder>"


def answers(body: str) -> list[tuple[str, str]]:
    """The commands of a block, each with the output that the guide shows."""
    found: list[tuple[str, list[str]]] = []
    for line in body.splitlines():
        if line.startswith(COMMAND):
            found.append((line, []))
        else:
            found[-1][1].append(line)
    return [(line, "\n".join(shown).strip()) for line, shown in found]


def output_of(line: str, options: argparse.Namespace) -> str:
    arguments = line.removeprefix(COMMAND).split()
    arguments[arguments.index("--path") + 1] = str(options.project)
    try:
        run = subprocess.run([options.godot, *arguments], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             encoding="utf-8", errors="replace", timeout=MOST_SECONDS)
    except subprocess.TimeoutExpired:
        return f"No end after {MOST_SECONDS} s."
    return FOLDER.sub(SHOWN_FOLDER, BANNER.sub("", run.stdout.replace("\r\n", "\n"))).strip()


def check_guide(path: Path, options: argparse.Namespace) -> tuple[list[str], int]:
    """The faults of one guide, and how many commands ran."""
    text = path.read_text(encoding="utf-8")
    faults: list[str] = []
    made: list[Path] = []
    ran = 0

    def run(block: re.Match) -> str:
        nonlocal ran
        if block["kind"] != "console":
            return block[0]
        written = []
        for line, shown in answers(textwrap.dedent(block["body"])):
            ran += 1
            made.extend(options.project / BASELINES / f"{name}.json" for name in SAVED.findall(line))
            given = output_of(line, options)
            good = fits(shown, given, VARIES)
            if not good and not options.write:
                faults.append(f"{path.name}: {line}\n--- the guide\n{shown}\n--- the program\n{given}")
            written += [line, shown if good and ANY_LINES.search(shown) else given]
        return f"{block['indent']}```console\n{textwrap.indent(chr(10).join(written), block['indent'])}\n{block['indent']}```"

    try:
        for block in BLOCK.finditer(text):
            if block["rest"].strip().startswith("res://"):
                file = options.project / block["rest"].strip().removeprefix("res://")
                if file.exists():
                    return [f"{path.name}: {file} exists already"], ran
                file.parent.mkdir(parents=True, exist_ok=True)
                made.append(file)
                file.write_text(textwrap.dedent(block["body"]), encoding="utf-8", newline="\n")
        after = BLOCK.sub(run, text)
        if options.write and after != text:
            path.write_text(after, encoding="utf-8", newline="\n")
            print(f"Recorded {path.name}. Read the difference.")
    finally:
        for file in made:
            file.unlink(missing_ok=True)
            file.with_name(file.name + ".uid").unlink(missing_ok=True)
            if file.parent.is_dir() and not any(file.parent.iterdir()):
                file.parent.rmdir()
    if not ran and any(block["rest"].strip() for block in BLOCK.finditer(text)):
        # Nothing would find a fault in the script of this guide.
        faults.append(f"{path.name}: it has a file, and no command that uses it")
    return faults, ran


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    parser.add_argument("--write", action="store_true")
    options = parser.parse_args(argv)
    options.project = options.project.resolve()
    guides = sorted(GUIDES.glob("*.md"))
    with ThreadPoolExecutor(AT_THE_SAME_TIME) as pool:
        results = list(pool.map(lambda path: check_guide(path, options), guides))
    for fault in (fault for faults, _ in results for fault in faults):
        print("FAILED " + fault)
    failed, ran = sum(len(faults) for faults, _ in results), sum(ran for _, ran in results)
    if not ran:
        print("No command was found in the guides.")
        return 1
    print(f"{failed} of the guides' examples failed." if failed else f"All {ran} commands of {len(guides)} guides answer as shown.")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
