#!/usr/bin/env python3
"""Check the guides for agents (addons/gubbins/skills/pitwall and docs/pitwall.md): each example in them is a real answer.

A block that begins with ```console has calls, each a line "> tool {arguments}", and the answer below each. This runs them
in order on the sample project and compares. Names of games, times, frame numbers and cursors may differ,
and so may whether a game ended before or during a call, how many messages and private values it had by then, how long a record took, for how many steps an input ran, and in which steps of it a value
left its range or had which value. A line [...] in
an answer stands for any lines. A cursor "<next>" is the one of the answer before.

The regressions it catches: a guide with a call that the tools refuse, or with an answer that they no longer give; and a
guide in the program that is not the one in the folder. docs_check.py checks the links and the sizes.

Usage: pitwall_guides_check.py --godot <editor binary> --pitwall <program> [--write] [--mark drawn|windows ...]
--write puts the answers into the guides. A block
"```console windows" runs only on Windows, and "```console drawn" only with --mark drawn, because it needs a graphics card.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

import pitwall_check
from docs_check import sections
from guide_answers import fits

ROOT = pitwall_check.ROOT
SKILL = ROOT / "addons" / "gubbins" / "skills" / "pitwall"
REFERENCE = ROOT / "docs" / "pitwall.md"
GUIDES = {"start": SKILL / "SKILL.md", **{path.stem: path for path in sorted((SKILL / "guides").glob("*.md"))}, "reference": REFERENCE}
BLOCK = re.compile(r"^```console([^\n]*)\n(.*?)^```$", re.MULTILINE | re.DOTALL)
CALL = re.compile(r"^> (\w+) (\{.*\})$")
GAME = re.compile(r"\b(harbour)-[0-9a-f]{4}\b")
SHOWN_GAME = "harbour-4f2a"
# Of a longer guide, the program first gives the start.
MOST_AT_ONCE = 8_000
# The names of the games of one block, in the order of their start.
SHOWN_GAMES = (SHOWN_GAME, "harbour-9c1e")
CURSOR = re.compile(r"next=(\w+-\d+)")
# What differs between two runs of the same call.
# A game says how many frames came only after its first second.
PACE = re.compile(r" \d+ frames? in (the last second|the engine's last count, which took more than a second because of a frame of at least \d+ \w+)\.")
# A line of Linux, and what a slow machine adds.
SOMETIMES = re.compile(r"\n  Open message windows of the system: not known here\.[^\n]*|, read over \d+ frames")
VARIES = ((PACE, ""), (SOMETIMES, ""), (CURSOR, "next=…"), (re.compile(r"\bframe \d+"), "frame …"), (re.compile(r"\b\d+ (s|min|h|ms)\b"), "… s"),
          # An input stays down until a frame saw it. The part `input` checks how long an input is down.
          (re.compile(r"\bdown for \d+ steps?"), "down for … steps"), (re.compile(r"\bin \d+ physics steps"), "in … physics steps"),
          (re.compile(r"\bphysics frames \d+ to \d+"), "physics frames …"), (re.compile(r"\(step \d+\)"), "(step …)"),
          (re.compile(r"(?:\d+(?: to \d+)? \(((?:worst )?[^()]*)\)(?:, |$))+", re.MULTILINE), r"… (\1)"), (re.compile(r"The record took .* us a step"), "The record took … us a step"), (re.compile(r"^(\d+), \d+ \| -?[\d.]+$", re.MULTILINE), r"\1, … | …"),
          (re.compile(r"the last number is #\d+"), "the last number is #…"), (re.compile(r" It ended during this call\."), ""),
          (re.compile(r"\d+ (path or private value was|paths or private values were) rewritten"), "… rewritten"),
          # When something in the list of a moment came.
          (re.compile(r"^-?\d+\.\d+ (?=[a-z ]+#?)", re.MULTILINE), "… "),
          # Live figures, and how many events a watch had by then.
          (re.compile(r"\b(now|middle|worst|worst 1 % from|worst [\w.]+) -?[\d.]+( ms)?"), r"\1 …"), (re.compile(r"\(\d+ (frames|values) in"), r"(… \1 in"),
          (re.compile(r"\b\d+\.\d+ (s|us)\b"), r"… \1"), (re.compile(r"\b\d+ ((?:new )?event)s?\b"), r"… \1s"), (re.compile(r"#\d+"), "#…"),
          # How many events a watch had by then, and whether the last one goes on, depend on the moment of the call.
          (re.compile(r"\b\d+\.… s\b"), "… s"), (re.compile(r"\b(?:still true|true for … s)"), "true …"), (re.compile(r"^(#… \w+: .*)(?:\n\1$)+", re.MULTILINE), r"\1"),
          # Which figures a machine gives depends on its system and its graphics driver.
          (re.compile(r"(These rules read a figure that has no value in this run, so they can miss a problem): .*"), r"\1: …"),
          # How fast a machine is.
          (re.compile(r"State of the frame: .*"), "State of the frame: …"),
          (re.compile(r"\bread \d+ MB since the start"), "read … MB since the start"),
          (re.compile(r"exit code -?\d{2,}"), "exit code …"), (re.compile(r"Load address: [0-9a-f]+"), "Load address: …"), (re.compile(r"\b0x[0-9a-fA-F]+|\(\S*0x\S*\)"), "0x…"))


def text_of(topic: str) -> str:
    """The guide as the tool gives it: without the header of the skill."""
    text = GUIDES[topic].read_text(encoding="utf-8")
    return re.sub(r"\A---\n.*?^---\n\n*", "", text, count=1, flags=re.MULTILINE | re.DOTALL)


def run_block(client: pitwall_check.Client, checks: pitwall_check.Checks, topic: str, body: str, write: bool, games: dict[str, str], running: list[str]) -> str:
    """Runs the calls of one block, and gives the block with the answers that it should have. `games` has the real name of
    each game, which stays known after its end, and `running` those that still run. A later block may go on with them."""
    calls: list[list[str]] = []
    for line in body.splitlines():
        if CALL.match(line):
            calls.append([line])
        else:
            calls[-1].append(line)
    cursor, written = "", []
    started: set[str] = set()
    for line, *shown_lines in calls:
        tool, arguments = CALL.match(line).groups()
        for shown_game, game in games.items():
            arguments = arguments.replace(shown_game, game)
        arguments = json.loads(arguments.replace("<next>", cursor))
        result = client.answer(client.begin(tool, **arguments)).get("result", {})
        content = result.get("content", [])
        given = "\n".join(part.get("text") or f"[a picture, {part.get('mimeType')}]" for part in content)
        if tool == "session" and arguments.get("action") == "start":
            free = [one for one in SHOWN_GAMES if one not in running]
            running.append(next((one for one in free if one not in started), free[0]))
            started.add(running[-1])
            games[running[-1]] = given.split(":", 1)[0]
        for shown_game, game in games.items():
            given = given.replace(game, shown_game)
        running[:] = [one for one in running if not given.startswith((f"{one}: ended", f"{one}: did not quit"))]
        cursor = (CURSOR.search(given) or [None, ""])[1]
        shown = "\n".join(shown_lines)
        good = fits(shown, given, VARIES)
        if write:
            checks.expect(good or not result.get("isError", True), f"{topic}: {line} has no new error", given)
        else:
            checks.expect(good, f"{topic}: {line} answers as the guide shows", given)
        written += [line, shown if good else GAME.sub(lambda name: name[0] if name[0] in games else SHOWN_GAME, given)]
    return "\n".join(written) + "\n"


def check_examples(checks: pitwall_check.Checks, options: argparse.Namespace) -> None:
    marks = {"", *options.mark, *(["windows"] if sys.platform == "win32" else [])}
    rights = ["--allow-change", *(["--allow-picture"] if "drawn" in marks else [])]
    with pitwall_check.Client(options, *rights) as client:
        games: dict[str, str] = {}
        running: list[str] = []
        for topic, path in GUIDES.items():
            whole = text_of(topic)
            good, given = client.call("guide", topic=topic)
            if given != whole:
                # Of a long one it gives the start, and each section on its own.
                start, parts = sections(whole)
                good = good and len(whole) > MOST_AT_ONCE and given.startswith(start) and "Pass the name of a section" in given
                given = start + "".join(client.call("guide", topic=topic, section=heading)[1] for heading in parts)
            checks.expect(good and given == whole, f"the program has the guide {topic} of the folder", given[:80])

            def run(block: re.Match, topic: str = topic) -> str:
                if block[1].strip() not in marks:
                    return block[0]
                return f"```console{block[1]}\n{run_block(client, checks, topic, block[2], options.write, games, running)}```"

            text = path.read_text(encoding="utf-8")
            after = BLOCK.sub(run, text)
            if options.write and after != text:
                path.write_text(after, encoding="utf-8", newline="\n")
                print(f"Recorded {path.relative_to(ROOT)}. Read the difference.")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--pitwall", required=True)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    parser.add_argument("--write", action="store_true")
    parser.add_argument("--mark", action="append", default=[], choices=["drawn", "windows"])
    options = parser.parse_args(argv)
    options.project = options.project.resolve()
    checks = pitwall_check.Checks()
    check_examples(checks, options)
    print(f"{checks.failed} check(s) failed." if checks.failed else f"All {checks.passed} checks passed.")
    return 1 if checks.failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
