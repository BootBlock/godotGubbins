#!/usr/bin/env python3
"""Check the watch of Pitwall's tool `figures` on the budgets of a project, on project/tests/remote/budget_game.tscn.

The regressions it catches: a figure without a window that reads as held, a figure that is over its budget again and again
and reads as held, a verdict of one tier that is told of another, a game that hides its faults because it never lets itself
be judged, a judgement of a game that an agent paused, slowed or changed, and a run without a verdict that reads as held.

Parts, one or more with --part:
- live (default): a game without a window.
- runs (default too): a watch for each run, in games without a window that are stopped, quit, crash and hang.
- drawn: games that draw, with a cap that is slower than the budget, and with a minimised window. It needs a graphics card,
  and on Windows run it through tools/hidden_desktop.py.

Usage: pitwall_budget_check.py --godot <editor binary> --pitwall <program> [--part <part> ...]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
import time
from pathlib import Path

from pitwall_check import ROOT, Checks, Client, add_card_option, drawn_launcher

SCENE = "res://tests/remote/budget_game.tscn"
NODE = "/root/BudgetGame"
# A verdict needs 2 s, and a row comes each 0.25 s.
JUDGED_S = 3.0
# budget_game.gd changes its tier 12 s after its start.
LARGE_TIER_S = 40.0
# Slower than the budget of 16.67 ms, and work that is longer than the budget and shorter than the cap.
CAP_FPS, WORK_MS = 30, 24
# The record of an event goes on for 5 s after the watch noted it, which is 2 s after its begin.
RECORD_S = 8.0
# Several spells of budget_game.gd.
SPELLS_S = 6.0


class Game:
    def __init__(self, client: Client, *arguments: str, **how: object) -> None:
        self.client = client
        self.id = client.call("session", action="start", scene=SCENE, args=list(arguments), **(how or {"headless": True}))[1].split(":", 1)[0]

    def call(self, tool: str, **arguments: object) -> tuple[bool, str]:
        return self.client.call(tool, game=self.id, **arguments)

    def press(self, key: str) -> None:
        self.call("session", action="pause")
        good, text = self.call("input", do=[{"key": key}])
        self.call("session", action="resume")
        if not good:
            raise SystemExit(f"The game did not get {key}:\n{text}")

    def watch(self, name: str, *names: str, **more: object) -> tuple[bool, str]:
        chosen = {"names": list(names)} if names else {}
        return self.call("figures", action="watch", name=name, on="budget", **chosen, **more)

    def events(self) -> str:
        return self.call("figures", action="events")[1]

    def line(self, name: str) -> str:
        """The line of the watch `name`."""
        found = re.search(rf"^{name} \(budget\): .*\n  (budgets .*)$", self.events(), re.MULTILINE)
        return found.group(1) if found else "none"

    def line_of_new(self, name: str, *names: str) -> str:
        """The line of a new watch after `JUDGED_S`."""
        self.watch(name, *names, after_s=0)
        time.sleep(JUDGED_S)
        line = self.line(name)
        self.call("figures", action="unwatch", name=name)
        return line


def check_choice(checks: Checks, game: Game) -> None:
    good, text = game.watch("wrong", "process.mean")
    checks.expect(not good and "process.mean is none of the figures" in text and "static_memory" in text, "a figure without a budget is refused, with those that have one", text)
    good, text = game.watch("all", after_s=0)
    checks.expect(good and "over its budget for 2 s" in text, "a watch on all budgets begins", text)
    game.watch("late", "nodes")
    line = game.line("late")
    checks.expect("1 not measured: nodes (the watch does not judge yet" in line, "the first seconds of a game are not judged", line)


def check_verdicts(checks: Checks, game: Game) -> None:
    time.sleep(SPELLS_S)
    line, late = game.line("all"), game.line("late")
    checks.expect(re.search(r"3 broken: .*objects worst \S+ \(budget 1\)", line) is not None and "static_memory worst" in line, "what is over its budget is broken, with its worst value", line)
    spells = re.search(r"1 over in short spells: orphan_nodes (\d+) % of the time, longest (?:at least )?(\S+) s, worst \S+ \(budget 500\)", line)
    checks.expect(spells is not None and 20 <= int(spells[1]) <= 80 and float(spells[2]) < 2, "what is over it again and again is not held", line)
    # The project names three of them, and each project has two for the free memory of the computer.
    checks.expect("ai/think worst 9.0 ms (budget 2.0 ms)" in line, "each row of the game's own that shares a budget is judged", line)
    # Linux tells how much memory is left only where its settings keep programs from taking more than there is.
    knows_commit = "machine_commit_free (it has no value)" not in line
    checks.expect(knows_commit or sys.platform == "linux", "the free commit memory has a value on Windows", line)
    checks.expect(f" {5 if knows_commit else 4} held" in line, "the others are held", line)
    checks.expect(f"{3 if knows_commit else 4} not measured: " in line and "frame.mean, gpu, video_memory (the game has no window)" in line, "what needs a picture or a renderer is not measured without a window", line)
    checks.expect("fps" not in line, "the time of the frame is not judged twice", line)
    checks.expect("does not judge yet" not in late and "not judged for long enough" in late, "after the first seconds the game is judged", late)


def wait_for_large_tier(game: Game) -> None:
    deadline = time.monotonic() + LARGE_TIER_S
    while game.client.node_value(game.id, NODE, "tier") != '"large"' and time.monotonic() < deadline:
        time.sleep(0.25)
    time.sleep(JUDGED_S)


def check_new_budgets(checks: Checks, game: Game) -> None:
    wait_for_large_tier(game)
    text, line = game.events(), game.line("all")
    checks.expect(re.search(r"objects worst \S+ \(budget 1, judged for \d+ s\)", line) is not None and re.search(r"held \([^)]*objects at 1,000,000,000 only for \d s", line) is not None,
                  "each budget of a figure has its own verdict", line)
    checks.expect(re.search(r"held \([^)]*resources only for \d+ s", line) is not None, "a figure that loses its budget keeps its verdict, with its time", line)
    checks.expect(re.search(r"held \([^)]*navigation_maps only for \d s", line) is not None, "a figure that gets its budget later is judged from then on", line)
    event = re.search(r"#\d+\b.*worst objects .*", text)
    checks.expect(event is not None and "then no longer measured" in event[0], "the open break of the old budget ends", text)


def check_not_judged(checks: Checks, game: Game) -> None:
    """Each of them stops all figures, also those that need no window."""
    game.press("N")
    line = game.line_of_new("film", "nodes")
    game.press("N")
    checks.expect("1 not measured: nodes (the game asked not to be judged)" in line, "a game can ask not to be judged", line)
    checks.expect("The game asked not to be judged for 100 % of the time" in line, "and the line tells for how long", line)
    line = game.line("all")
    checks.expect(re.search(r"asked not to be judged for [1-4]\d % of the time", line) is not None, "also where it asks only for a part of the run", line)
    game.press("S")
    line = game.line_of_new("slow", "nodes")
    game.press("S")
    checks.expect("nodes (the game does not run at its own speed)" in line, "a slowed game is not judged", line)
    game.call("session", action="pause")
    line = game.line_of_new("paused", "nodes")
    game.call("session", action="resume")
    checks.expect("nodes (the game is paused by Pitwall)" in line, "nor one that an agent paused", line)
    good, text = game.call("experiment", action="try", measure=False, changes=[{"path": NODE, "property": "speed", "value": 7}])
    checks.expect(good, "an experiment begins", text)
    line = game.line_of_new("tried", "nodes")
    game.call("experiment", action="undo")
    checks.expect("nodes (an experiment changes the game)" in line, "nor one that an agent changed", line)
    line = game.line_of_new("again", "nodes")
    checks.expect("1 held" in line, "after all of them the game is judged again", line)


def check_end(checks: Checks, game: Game) -> None:
    before = game.line("all")
    game.call("figures", action="unwatch", name="all")
    after = game.line("all")
    broken = re.compile(r"\d+ broken: [^(]*")
    checks.expect(broken.search(after) is not None and broken.findall(before) == broken.findall(after), "a watch that ended keeps its verdict", before + "\n" + after)


def check_live(checks: Checks, options: argparse.Namespace) -> None:
    with Client(options, "--allow-change") as client:
        game = Game(client)
        for part in (check_choice, check_verdicts, check_new_budgets, check_not_judged, check_end):
            part(checks, game)
        client.stop()
        check_least_figures(checks, Game(client, "--tier=counts"))
        client.stop()


def check_least_figures(checks: Checks, game: Game) -> None:
    # Its records are long.
    game.call("figures", action="limits", set={"chars_in_5_min": 100_000})
    game.watch("all", after_s=0)
    time.sleep(RECORD_S)
    record = game.call("figures", action="events", number=1)[1]
    checks.expect("| nodes" in record and "work.mean" not in record, "no figure is read that no budget needs", record)
    game.press("T")
    time.sleep(JUDGED_S)
    line = game.line("all")
    checks.expect("frame.mean, gpu (the game has no window)" in line, "a budget for the frame that comes later is known", line)
    number = re.search(r"\blast #(\d+)", game.events())
    # Alone, because a change of the budgets makes the watch look for new figures too.
    game.press("R")
    time.sleep(RECORD_S - JUDGED_S)
    record = game.call("figures", action="events", number=int(number[1]) if number else 0)[1]
    checks.expect("work.mean" in record, "and then the figures that it needs are read", record)
    line = game.line("all")
    checks.expect("late/think worst 9.0 ms (budget 2.0 ms" in line, "a figure that the game adds later is judged", line)


def check_drawn(checks: Checks, options: argparse.Namespace) -> None:
    def line_of(*arguments: str, in_front: bool = True) -> str:
        line = Game(client, f"--cap={CAP_FPS}", *arguments, in_front=in_front).line_of_new("all", "frame.mean", "nodes")
        client.stop()
        return line

    with Client(options, "--launcher", drawn_launcher(options, "forward_plus")) as client:
        line = line_of()
        checks.expect("2 held" in line, "a frame that only a slow cap holds is within its budget", line)
        line = line_of(f"--work={WORK_MS}")
        worst = re.search(r"1 broken: frame\.mean worst ([\d.]+) ms \(budget 16\.67 ms\)", line)
        checks.expect(worst is not None and WORK_MS <= float(worst[1]) < 1000 / CAP_FPS, "the work in such a frame is judged, without the wait", line)
        game = Game(client, "--tier=counts", f"--cap={CAP_FPS}", f"--work={WORK_MS}", in_front=True)
        game.watch("all", after_s=0)
        game.press("T")
        time.sleep(JUDGED_S)
        line = game.line("all")
        client.stop()
        worst = re.search(r"frame\.mean worst ([\d.]+) ms \(budget 16\.67 ms", line)
        checks.expect(worst is not None and WORK_MS <= float(worst[1]) < 1000 / CAP_FPS, "also where the budget for the frame comes later", line)
        line = line_of(in_front=False)
        checks.expect("1 held" in line and "frame.mean (the window is minimised)" in line, "without its picture only the frame is not judged", line)
        game = Game(client, f"--cap={CAP_FPS}", "--low-processor", in_front=True)
        game.call("figures", action="watch", name="draws", when="draw_calls > 0")
        line = game.line_of_new("all", "frame.mean")
        text = game.events()
        client.stop()
        checks.expect("frame.mean (the game draws only what changes)" in line, "a game that draws only what changes has no verdict on its frame", line)
        checks.expect("draws (draw_calls > 0): 1 event," in text, "but a watch on its draw calls sees them", text)


KEPT = {"action": "watch", "name": "budget", "on": "budget", "each_run": True, "after_s": 0}
VERDICT = r"Budgets in this run \(\d+ s judged\): \d+ broken: .*static_memory worst .* Kept watch \"budget\""


def line_of_run(text: str, game: str) -> str:
    """The line of the kept watch under the line of `game`."""
    found = re.search(rf"^{game}: .*\n(?:  (?!Kept|Budgets|Not known|The watch).*\n)*  (.*Kept watch.*)$", text, re.MULTILINE)
    return found.group(1) if found else "none in: " + text


def check_runs(checks: Checks, options: argparse.Namespace) -> None:
    with tempfile.TemporaryDirectory() as folder, Client(options) as client:
        good, text = client.call("figures", **KEPT)
        checks.expect(good and "No game runs now." in text, "a watch for each run begins without a game", text)
        good, text = client.call("session", action="start", scene=SCENE, headless=True)
        game = text.split(":", 1)[0]
        checks.expect("Budgets in this run (" in line_of_run(text, game), "the answer of the start has its line", text)
        Path(folder, "project.godot").write_text('[application]\nconfig/name="Another"\n', encoding="utf-8")
        with Client(argparse.Namespace(**{**vars(options), "project": folder})) as stranger:
            stranger.call("figures", **KEPT)
            stranger.call("session", action="status")
            text = client.call("session", action="status")[1]
            checks.expect("Watches of agents" not in text, "a watch of another project does not begin in the game", text)
        with Client(options) as other:
            good, text = other.call("figures", **{**KEPT, "names": ["nodes"]})
            checks.expect(good and f"{game}: it runs there from now on." in text, "a watch begins in a game that runs already", text)
            time.sleep(JUDGED_S)
            text = line_of_run(other.call("session", action="status")[1], game)
            checks.expect(re.search(r"judged\): 1 held\. The watch began \d+ s after the start of the game\.", text) is not None, "each agent reads the verdict of its own watch", text)
        text = line_of_run(client.call("session", action="status")[1], game)
        checks.expect(re.search(VERDICT, text) is not None, "`status` tells of the run without a question", text)
        text = client.stop()[1]
        checks.expect(", exit code 0." in text and re.search(VERDICT, text) is not None, "`stop` tells of the whole run", text)
        client.call("figures", action="watch", name="words", on="log", match="last words", each_run=True)
        client.call("figures", action="watch", name="fading", when="value.order > 5", values=[{"name": "order", "path": "Fading", "property": "process_priority"}], each_run=True)
        client.call("figures", action="watch", name="drawn", when="draw_calls > 1", each_run=True)
        client.call("figures", action="watch", name="grows", when="slope(static_memory, 30s) > 0", each_run=True)
        for end, wanted, what in (("quit", VERDICT, "a game that is closed leaves its verdict"), ("crash", r"Not known: the game ended without its verdict\.", "a game that crashes has none, and is not called held")):
            game = Game(client, f"--end={end}").id
            status = client.call("session", action="status", game=game, wait_s=50)[1]
            text = line_of_run(status, game)
            checks.expect(re.search(wanted, text) is not None, what, text)
            if end == "quit":
                checks.expect("drawn (draw_calls > 1): not measured: draw_calls (the game has no window), ran until" in status, "a figure without a window is not told as no event", status)
                checks.expect("grows (slope(static_memory, 30s) > 0): not measured: the condition needs more time, ran until" in status, "a run that is too short for a slope names no value as missing", status)
                checks.expect("words (log): 1 event, ran until the end of the game." in status, "the verdict has what the log got in the last frame", status)
                checks.expect("order had no value at the end of the watch: its node was gone for " in status, "the verdict tells of a node that went", status)
        for name in ("words", "fading", "drawn", "grows"):
            client.call("figures", action="unwatch", name=name)
        game = Game(client, "--end=hang").id
        client.call("session", action="status", wait_s=50)
        text = client.call("session", action="stop")[1]
        checks.expect("ended by force" in text and "Not known: the game did not answer before its end." in text, "a game that hangs is ended, and its verdict is not known", text)
        client.call("figures", action="unwatch", name="budget")
        text = client.call("session", action="status")[1]
        checks.expect("Kept watch" not in text, "after its end no answer tells of it", text)


PARTS = {"live": check_live, "runs": check_runs, "drawn": check_drawn}


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--pitwall", required=True)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    parser.add_argument("--part", action="append", choices=PARTS)
    add_card_option(parser)
    options = parser.parse_args(argv)
    options.project = options.project.resolve()
    checks = Checks()
    for name in options.part or ["live", "runs"]:
        with checks.part(name):
            PARTS[name](checks, options)
    print(f"{checks.failed} check(s) failed." if checks.failed else f"All {checks.passed} checks passed.")
    return 1 if checks.failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
