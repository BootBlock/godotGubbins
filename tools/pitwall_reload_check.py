#!/usr/bin/env python3
"""Check the action `reload` of Pitwall's tool `experiment`, on project/tests/remote/reload_game.tscn,
reload_waiter.tscn and reload_party.tscn.

Parts, one or more with --part:
- live (default): a game without a window. New code of scripts that run, the undo, and each refusal.
- drawn: a game that draws. An error in a shader is told and the old one stays, and a shader is measured. It needs a
  graphics card, and on Windows run it through tools/hidden_desktop.py.

It changes files below project/tests/remote/reload and always puts them back.

The regressions it catches: an object that loses its values or runs old code, a script that extends a changed one and is
left with the old places of its variables, broken code that reaches the game, a change that other computers get unasked, and an undo that leaves the new code.

Usage: pitwall_reload_check.py --godot <editor binary> --pitwall <program> [--part <part> ...]
"""

from __future__ import annotations

import argparse
import contextlib
import sys
from collections.abc import Iterator
from pathlib import Path

from pitwall_check import ROOT, Checks, Client, add_card_option, drawn_launcher

SCENE = "res://tests/remote/reload_game.tscn"
WAITER_SCENE = "res://tests/remote/reload_waiter.tscn"
PARTY_SCENE = "res://tests/remote/reload_party.tscn"
NODE = "/root/ReloadGame"
FOLDER = "res://tests/remote/reload/"
BOAT, FERRY, WAITER, VISITOR, WATER, WAVES = (FOLDER + name for name in ("boat.gd", "ferry.gd", "waiter.gd", "visitor.gd", "water.gdshader", "waves.gdshaderinc"))


class Files:
    """The files of the game, with other texts for a while."""

    def __init__(self, project: Path) -> None:
        self.project = project

    @contextlib.contextmanager
    def changed(self, *changes: tuple[str, str, str]) -> Iterator[None]:
        before: dict[Path, bytes] = {}
        try:
            for path, old, new in changes:
                file = self.project / path.removeprefix("res://")
                before.setdefault(file, file.read_bytes())
                text = file.read_text(encoding="utf-8")
                if old not in text:
                    raise ValueError(f"{path} has no {old!r}")
                file.write_bytes(text.replace(old, new).encode("utf-8"))
            yield
        finally:
            for file, content in before.items():
                file.write_bytes(content)


def reload(client: Client, game: str, *files: str, measure: bool = False, **more: object) -> tuple[bool, str]:
    return client.call("experiment", action="reload", game=game, files=list(files), measure=measure, **more)


def undo(client: Client, game: str) -> str:
    return client.call("experiment", action="undo", game=game)[1]


def state(client: Client, game: str) -> str:
    """The values of the game, without the line before them that names the frame."""
    return client.call("inspect", game=game, view="node", path=NODE, properties=["said", "heard", "load_kg", "crew", "depth"])[1].partition("Properties:")[2]


def check_live(checks: Checks, options: argparse.Namespace) -> None:
    files = Files(options.project)
    with Client(options, "--allow-change") as client:
        game = client.call("session", action="start", scene=SCENE, headless=True)[1].split(":", 1)[0]
        own = state(client, game)
        checks.expect("boat old ferry old" in own and "load_kg = 7" in own, "the game begins with the old code", own)
        good, text = reload(client, game, BOAT)
        checks.expect(not good and "has the code of this file already" in text, "a file without a change is refused", text)

        with files.changed((BOAT, "boat old", "boat new"), (BOAT, "height * 1.0", "height * 3.0")):
            good, text = reload(client, game, BOAT)
            checks.expect(good and f"New code: {BOAT}. Loaded again, because they extend it: {FERRY}." in text, "a base is loaded, and with it what extends it", text)
            checks.expect("first values" in text, "the answer tells of the code of static variables", text)
            now = state(client, game)
            checks.expect("boat new ferry old" in now and "load_kg = 7" in now and "crew = 3" in now and "depth = 15" in now, "objects run the new code and keep their values, also of an inner class", now)
            text = undo(client, game)
            checks.expect("each value is back" in text and state(client, game) == own, "undo gives the old code back, while the file has the new one", (text, state(client, game)))

            good, text = reload(client, game, BOAT, measure=True, wait_s=50)
            checks.expect(good and "Cost of the new code:" in text and "Main thread: " in text, "code that loses nothing is measured in turns", text)
            checks.expect(state(client, game) == own, "and the old code is back after it", state(client, game))

        with files.changed((BOAT, "return \"boat old", "return \"boat new"), (FERRY, "name_now() -> String:\n\treturn \"ferry old\"", "name_now() -> String:\n\treturn 5")):
            good, text = reload(client, game, BOAT, FERRY)
            checks.expect(not good and "the new code does not load" in text and "ferry.gd:" in text, "an error in one file is told with its line", text)
            checks.expect(state(client, game) == own, "and no file of the call changed", state(client, game))

        with files.changed((BOAT, "name_now", "name_then"), (FERRY, "name_now", "name_then"), (FERRY, "heard old", "heard new")):
            good, text = reload(client, game, FERRY, BOAT)
            checks.expect(good and "name_now" in text and "heard new" in state(client, game), "two files that need each other load in the order that works", text)
            text = undo(client, game)
            checks.expect("each value is back" in text and state(client, game) == own, "and both go back", text)

        with files.changed((BOAT, "var load_kg := 1", "var keel := 4\nvar load_kg := 1")):
            good, text = reload(client, game, BOAT)
            checks.expect(not good and "- variables: " in text and "keel (new)" in text and '"accept": ["variables"]' in text, "a new variable is refused, and the answer says how to go on", text)
            good, text = reload(client, game, BOAT, accept=["variables"])
            now = state(client, game)
            checks.expect(good and "load_kg = 7" in now and "crew = 3" in now and "ferry old" in now, "accepted, each object keeps its other values, though their places moved", (text, now))
            checks.expect("each value is back" in undo(client, game) and state(client, game) == own, "and the undo keeps them too", state(client, game))
            good, text = reload(client, game, BOAT, measure=True, accept=["variables"])
            checks.expect(not good and '"measure": false' in text, "what loses something is not measured", text)

        with files.changed((FERRY, "extends \"res://tests/remote/reload/boat.gd\"", "extends Node")):
            good, text = reload(client, game, FERRY)
            checks.expect(not good and "extends something else" in text, "another base is refused", text)

        with files.changed((WATER, "raised(strength)", "raised(strength) * 0.5"), (WAVES, "value * 2.0", "value * 3.0")):
            good, text = reload(client, game, WATER, WAVES)
            checks.expect(good and "nobody compiled the shaders" in text, "shaders load in a game without a window, and the answer says what nobody checked", text)
            checks.expect("each value is back" in undo(client, game), "and go back", text)

        for name, path, word in (("a compute shader", "res://x.glsl", "pipeline"), ("C#", "res://x.cs", "C#"), ("a resource", "res://x.tres", "use `try`"), ("a file that is not loaded", "res://tests/remote/effects_work.gd", "is not loaded")):
            good, text = reload(client, game, path)
            checks.expect(not good and word in text, f"{name} is refused", text)
        client.call("session", action="stop", game=game)

        # A loaded script that starts threads is a risk for each reload, so it has a game of its own.
        game = client.call("session", action="start", scene=WAITER_SCENE, headless=True)[1].split(":", 1)[0]
        with files.changed((WAITER, "print(\"done\")", "print(\"over\")")):
            good, text = reload(client, game, WAITER)
            checks.expect(not good and all(one in text for one in ("- awaits: ", "waiter.gd: wait_long", "- threads: ", "- lambdas: ", "waiter.gd: on_done")), "awaits, threads and lambdas are refused together", text)
        client.call("session", action="stop", game=game)

        # Only a part of this tree is connected, and its script extends the changed one.
        game = client.call("session", action="start", scene=PARTY_SCENE, headless=True)[1].split(":", 1)[0]
        with files.changed((VISITOR, "hello old", "hello new"), (BOAT, "boat old", "boat new")):
            good, text = reload(client, game, VISITOR)
            checks.expect(not good and "connected to other computers" in text, "code of a part of the tree with a connection of its own is refused", text)
            good, text = reload(client, game, BOAT)
            checks.expect(good, "code that only the rest of the game uses is not", text)
            undo(client, game)
            good, text = reload(client, game, VISITOR, allow_connected=True)
            checks.expect(good and "guest.gd" in text, "with the consent of the user it loads", text)
        client.call("session", action="stop", game=game)


def check_drawn(checks: Checks, options: argparse.Namespace) -> None:
    # With a thread of its own, the renderer compiles after the call that changed the code.
    for thread in ("safe", "separate"):
        check_drawn_by(checks, options, thread)


def check_drawn_by(checks: Checks, options: argparse.Namespace, thread: str) -> None:
    files = Files(options.project)
    with Client(options, "--allow-change", "--allow-picture", "--launcher", drawn_launcher(options, "forward_plus", thread)) as client:
        game = client.call("session", action="start", scene=SCENE)[1].split(":", 1)[0]
        for path, old, new, word in ((WATER, "raised(strength)", "raised(nothing)", "nothing"), (WAVES, "value * 2.0", "value * none", "none")):
            with files.changed((path, old, new)):
                good, text = reload(client, game, path)
                checks.expect(not good and "does not load" in text and word in text, f"an error in {path.rsplit('/', 1)[-1]} is told, and the old one stays (render thread {thread})", text)
        # Each file alone does not fit the other one.
        plain = client.picture(game=game)[2]
        with files.changed((WATER, "raised(", "lifted("), (WAVES, "raised(", "lifted(")):
            good, text = reload(client, game, WATER, WAVES)
            checks.expect(good, f"a shader and its include change together (render thread {thread})", text)
            # The new code draws the same, so only the card can differ.
            checks.expect(client.picture(game=game)[2] != plain != b"", f"a card shows while the new code is in the game (render thread {thread})")
            text = undo(client, game)
            checks.expect(client.picture(game=game)[2] == plain, f"the card of the new code goes with the undo (render thread {thread})")
            checks.expect("each value is back" in text, f"and go back together (render thread {thread})", text)
        with files.changed((WATER, "ALBEDO = vec3(raised(strength));", "float sum = 0.0;\n\tfor (int i = 0; i < 4000; i++) {\n\t\tsum += sin(float(i) + UV.x);\n\t}\n\tALBEDO = vec3(raised(strength) + sum * 0.001);")):
            text = reload(client, game, WATER, measure=True, wait_s=50)[1]
            print(text)
            checks.expect("Graphics card: +" in text and " more than the " in text, f"a heavy shader has a clear cost for the graphics card (render thread {thread})", text)
        client.call("session", action="stop", game=game)


PARTS = {"live": check_live, "drawn": check_drawn}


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
    for name in options.part or ["live"]:
        with checks.part(name):
            PARTS[name](checks, options)
    print(f"{checks.failed} check(s) failed." if checks.failed else f"All {checks.passed} checks passed.")
    return 1 if checks.failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
