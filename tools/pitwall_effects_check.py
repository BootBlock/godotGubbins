#!/usr/bin/env python3
"""Check the action `effects` of Pitwall's tool `experiment`, on a game that has every effect (project/tests/remote/effects_game.gd).

Parts, one or more with --part:
- live (default): a game without a window. Which effects are found, that each goes back, and what is refused.
- settle: how many frames after a switch the time of the graphics card still falls or rises, for each effect. None may
  need more than the table in src/core/visual_effects.cpp leaves out. --frames keeps the times of each frame.
- left-out: an effect that is a node, switched off by its layers, gives the picture without the node.
- table: every effect of a drawn game gets a cost, and the game has all its own values after it.

All but `live` draw, so they need a graphics card, and on Windows run them through tools/hidden_desktop.py.

The regressions it catches: an effect that the survey misses or that keeps the changed value, a switch that leaves the
effect's work in the frame, and a measurement that counts frames in which an effect still builds up.

Usage: pitwall_effects_check.py --godot <editor binary> --pitwall <program> [--part <part> ...] [--frames <file>]
"""

from __future__ import annotations

import argparse
import json
import re
import statistics
import subprocess
import sys
from pathlib import Path

from pitwall_check import ROOT, Checks, Client, add_card_option, card_arguments, drawn_launcher

SCENE = "res://tests/remote/effects_game.tscn"
NODE = "/root/EffectsGame"
TABLE = ROOT / "src" / "core" / "visual_effects.cpp"
LIMIT_S = 240
SCATTERING = "subsurface_scattering"
# The last frames of a turn, which are taken to be settled.
TAIL = 30
# The mean of so many frames is compared with that of the tail: half of what a turn counts.
WINDOW = 10
# A difference below this part of the effect's own cost, or below this time, is none.
MOST_PART = 0.05
LEAST_MS = 0.01
# A switch does something where at least so many of the 12 pairs of turns differ in the same direction.
SAME_PAIRS = 11
# The one that can also save time: a 3D picture smaller than the window.
SAVES = "upscaling"


def settle_frames() -> dict[str, int]:
    """By effect: the frames that the tool does not count."""
    source = TABLE.read_text(encoding="utf-8")
    values = {name: int(value) for name, value in re.findall(r"constexpr std::size_t (SETTLE\w*) = (\d+);", source)}
    return {effect: values[name] for effect, name in re.findall(r'^\t\t\{ "(\w+)", "[^"]*", (SETTLE\w*) \},$', source, re.MULTILINE)}


def effects(client: Client, game: str, **more: object) -> tuple[bool, str]:
    return client.call("experiment", action="effects", game=game, **more)


def is_own(client: Client, game: str) -> bool:
    return "is_own = true" in client.call("inspect", game=game, view="node", path=NODE, properties=["is_own"])[1]


def check_live(checks: Checks, options: argparse.Namespace) -> None:
    known = list(settle_frames())
    with Client(options, "--allow-change") as client:
        def start(*arguments: str) -> str:
            return client.call("session", action="start", scene=SCENE, headless=True, args=list(arguments))[1].split(":", 1)[0]

        game, writes = start(), start("--writes-glow")
        checks.expect(is_own(client, game), "the game begins with its own values")

        good, text = effects(client, game, wait_s=0)
        missed = [one for one in known if one != SCATTERING and f"({one})" not in text and f"({one}:effects_work)" not in text]
        checks.expect(good and not missed and "Off, or not in use" not in text, "every effect of the game is found, and none is called off", (missed, text))
        checks.expect(f"({SCATTERING})" not in text and f"{SCATTERING}: in use, but Godot tells nobody" in text, "the one whose own value nobody can read is only measured by its name", text)
        checks.expect("All of these together: " in text, "and the last row is all of them", text)
        text = client.call("experiment", action="undo", game=game)[1]
        checks.expect("You ended it" in text and is_own(client, game), "undo gives the game all its own values", text)

        good, text = effects(client, game, effects=["glow", "sun_shadows"], rows=[{"name": "The camera", "path": "Camera3D", "property": "fov", "off": 20}], wait_s=50)
        wanted = ("What the game pays for each effect", "Glow (glow):", "Shadows of the directional lights (sun_shadows):", "The camera:", "All of these together:", "The game was paused")
        checks.expect(good and all(one in text for one in wanted), "two effects and a row of the agent's own are measured", text)
        checks.expect(text.count("Main thread: ") == 4 and "Graphics card: not measured" in text, "each row has a cost of the main thread, and none of a card that drew nothing", text)
        checks.expect(is_own(client, game), "and the game has its own values after it", text)

        good, text = effects(client, game, effects=[SCATTERING], wait_s=50)
        checks.expect(good and "each value that can be read is back.\nNot checked:\n  the renderer's quality" in text and "Main thread: " in text, "by its name it is, and the answer says what nobody checked", text)

        good, text = effects(client, writes, effects=["glow", "fog"], wait_s=50)
        rows = dict(re.findall(r"^  (\S.*):\n    (.*)$", text, re.MULTILINE))
        checks.expect("Not measured: the game writes" in rows.get("Glow (glow)", "") and "Main thread: " in text.split("Fog (fog):")[-1], "an effect that the game writes itself ends only its own row", text)
        together = text.split("All of these together, without Glow (glow):")[-1]
        checks.expect(together != text and together.startswith("\n    Graphics card: "), "and the row of all goes on without it", text)
        checks.expect(is_own(client, writes), "and the game keeps what it wrote", text)

        for name, more, word in (("an unknown effect", {"effects": ["bloom"]}, "The effects are: ssao, "), ("a row without a property", {"rows": [{"name": "x", "path": "Camera3D", "off": 1}]}, "needs `name`"),
                                 ("a row of a node that is not there", {"rows": [{"name": "x", "path": "Grass", "property": "visible", "off": False}]}, "Grass")):
            good, text = effects(client, game, **more)
            checks.expect(not good and word in text, f"{name} is refused", text)
        for one in (game, writes):
            client.call("session", action="stop", game=one)

        for holder in ("grid", "solid", "shader"):
            game = start(f"--scatters-by={holder}")
            text = effects(client, game, wait_s=0)[1]
            checks.expect(f"{SCATTERING}: in use, but Godot tells nobody" in text, f"scattering is found where only this has it: {holder}", text)
            client.call("session", action="stop", game=game)


def run_game(options: argparse.Namespace, argument: str, line: str) -> list[dict]:
    """Runs the game by itself with `argument`, and gives what it printed in the lines that begin with `line`."""
    command = [options.godot, "--path", str(options.project), "--xr-mode", "off", "--rendering-method", "forward_plus", *card_arguments(options), SCENE, "--", argument]
    done = subprocess.run(command, capture_output=True, encoding="utf-8", errors="replace", timeout=LIMIT_S)
    lines = done.stdout.splitlines()
    print("\n".join(one for one in lines if one.startswith("card: ") or "ERROR" in one) + done.stderr[:2000])
    return [json.loads(one.removeprefix(line)) for one in lines if one.startswith(line)]


def settled_after(turns: list[list[float]], cost: float) -> int:
    """After how many frames each later window of the time is that of the turn's end. The middle of the turns is taken, so
    that the work of another program in one of them says nothing."""
    times = [statistics.median(frame) for frame in zip(*turns)]
    end = statistics.fmean(times[-TAIL:])
    most = max(LEAST_MS, MOST_PART * cost)
    for first in range(len(times) - WINDOW, -1, -1):
        if abs(statistics.fmean(times[first:first + WINDOW]) - end) > most:
            return first + 1
    return 0


def check_settle(checks: Checks, options: argparse.Namespace) -> None:
    found = run_game(options, "--settle", "settle: ")
    if options.frames is not None:
        options.frames.write_text(json.dumps(found), encoding="utf-8")
    left_out = settle_frames()
    checks.expect({one["id"] for one in found} == set(left_out), "the game switches every effect", [one["id"] for one in found])
    for one in found:
        on, off = (statistics.median(time for turn in one[state] for time in turn[-TAIL:]) for state in ("on", "off"))
        needed = [settled_after(one[state], abs(on - off)) for state in ("off", "on")]
        print(f"settle: {one['id']}: {on:.3f} ms on, {off:.3f} ms off, settled {needed[0]} frames after off and {needed[1]} after on, {left_out[one['id']]} do not count")
        above = sum(statistics.median(with_it[-TAIL:]) > statistics.median(without[-TAIL:]) for with_it, without in zip(one["on"], one["off"]))
        below = len(one["on"]) - above if one["id"] == SAVES else 0
        checks.expect(max(above, below) >= SAME_PAIRS, f"{one['id']}: it changes the time of the graphics card, so its switch does something", (on, off, above))
        checks.expect(max(needed) <= left_out[one["id"]], f"{one['id']}: its time is steady in each frame that counts", needed)


def check_left_out(checks: Checks, options: argparse.Namespace) -> None:
    found = run_game(options, "--leaves-out", "left out: ")
    checks.expect(len(found) == 4, "the game drew each effect that is a node", found)
    for one in found:
        print(f"left out: {one}")
        checks.expect(one["from_hidden"] <= 1 < one["from_shown"], f"{one['id']}: without its layers the picture is the one without the node", one)


def check_table(checks: Checks, options: argparse.Namespace) -> None:
    launcher = drawn_launcher(options, "forward_plus")
    with Client(options, "--allow-change", "--launcher", launcher) as client:
        game = client.call("session", action="start", scene=SCENE)[1].split(":", 1)[0]
        text = effects(client, game, wait_s=50)[1]
        while "The measurement runs, " in text:
            text = client.call("experiment", action="status", game=game, wait_s=50)[1]
        print(text)
        table = text.split("What the game pays for each effect", 1)[-1]
        missed = [one for one in settle_frames() if one != SCATTERING and not re.search(rf"\({one}(?::effects_work)?\):\n    Graphics card: (?:no clear cost, )?[+-]", table)]
        checks.expect(not missed, "every effect has a cost of the graphics card", missed)
        checks.expect(is_own(client, game), "the game has its own values after it", client.call("inspect", game=game, view="node", path=NODE, properties=["changed"])[1])
        errors = client.call("logs", game=game, kinds=["error"])[1]
        checks.expect("ERROR" not in errors and "error: " not in errors, "no switch makes an error of the engine", errors)
        client.call("session", action="stop", game=game)

        game = client.call("session", action="start", scene=SCENE, args=["--fsr2"])[1].split(":", 1)[0]
        text = effects(client, game, effects=["taa", "upscaling"], wait_s=50)[1]
        print(text)
        checks.expect("taa (the upscaler does its work)" in text and "(upscaling): " in text and "scaling_3d_mode" in text, "an upscaler that mixes frames is turned off whole, and TAA has no row beside it", text)
        client.call("session", action="stop", game=game)

        game = client.call("session", action="start", scene=SCENE, args=["--fsr2", "--above-full-size"])[1].split(":", 1)[0]
        text = effects(client, game, effects=["taa", "upscaling"], wait_s=0)[1]
        checks.expect("(taa): " in text and "the upscaler does its work" not in text and "scaling_3d_mode" in text and text.count("use_taa") == 1, "above full size the engine keeps TAA, so it has a row of its own", text)
        client.call("session", action="stop", game=game)


PARTS = {"live": check_live, "settle": check_settle, "left-out": check_left_out, "table": check_table}


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--pitwall", required=True)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    parser.add_argument("--part", action="append", choices=PARTS)
    add_card_option(parser)
    parser.add_argument("--frames", type=Path, help="a file for the times of each frame of the part settle")
    options = parser.parse_args(argv)
    options.project = options.project.resolve()
    checks = Checks()
    for name in options.part or ["live"]:
        with checks.part(name):
            PARTS[name](checks, options)
    print(f"{checks.failed} check(s) failed." if checks.failed else f"All {checks.passed} checks passed.")
    return 1 if checks.failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
