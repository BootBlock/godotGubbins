#!/usr/bin/env python3
"""Check the pitwall program from outside: an agent's client starts it, and it starts, reads, pauses and stops real, headless
games (project/tests/remote/pitwall_game.tscn, watch_game.tscn for the records of values, and compare_game.tscn
for two runs).

The regressions it catches: a game that is not found after its start, or whose error, stack or arguments do not arrive; a
step that lets another number of physics frames pass; a game that hangs and makes `status` or `logs` wait, or that cannot
be stopped; a call that may wait 50 s and gives up sooner, because the game is busy; a crash that is not in the logs; a
record that misses a step, names a wrong one, reads a value at another moment, or leaves work behind in the game; an
exit code that is lost, because the program that started the game ends late; a game that stays after its server was ended by force, also while a later
game of that server runs or its main thread hangs; a key or a mouse button that stays down after a call, in whatever way the call
ended; a click on a control or a body of the world that something covers, or that lands beside it, or that never
comes because the game's windows are windows of the system; a drag that drops its item when it is cut, or whose end is
told wrongly; a finger or a gamepad that presses something else, or nothing, while the answer says that it did; a game that is not paused as before, or whose own pause
is lost; a finding whose text differs
between the link, the button and a script; and text on the program's output that is no message.

Usage: pitwall_check.py --godot <editor binary> --pitwall <program> [--project <folder>] [--part <name> ...]
The project is staged and imported. It exits with 0 when every check passed. The parts follow each other, because each
expects no other game of the project. Only `killed`, `compare`, `fixed` and `performance` run several games at a time.

The part `not-built` needs a library without the modules guide and advisor, so it runs only where --part names it.

The part `cost` measures for about two minutes, so it too runs only where --part names it.

The part `picture` needs a graphics card, so it runs only where --part names it. It starts drawn games, minimised and
without the focus, from a copy of the project, and takes a picture of four known colours on each renderer. The
regressions it catches: a picture that is empty, old, upside down or in wrong colours, or that never comes, because the
window is minimised, nothing changes, or another thread draws.

The part `experiment-drawn` needs a graphics card too, and runs only where --part names it. It measures a change of a
drawn game on each renderer, and looks at each frame that the game shows meanwhile.

The part `person-drawn` needs a graphics card as well, and runs only where --part names it. It looks at the cards that ask
the person for a key.
"""

from __future__ import annotations

import argparse
import base64
import contextlib
import functools
import itertools
import json
import os
import queue
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from collections.abc import Iterator
from pathlib import Path

import time_limit

ROOT = Path(__file__).resolve().parents[1]
SCENE = "res://tests/remote/pitwall_game.tscn"
WATCH_SCENE = "res://tests/remote/watch_game.tscn"
FINDINGS_SCENE = "res://tests/remote/findings_game.tscn"
FIGURES_SCENE = "res://tests/remote/figures_game.tscn"
CHANGE_TEXTURE = "res://tests/remote/change_texture.tres"
COVER_SCENE = "res://tests/remote/cover_game.tscn"
CHANGE_SCENE = "res://tests/remote/change_game.tscn"
COMPARE_SCENE = "res://tests/remote/compare_game.tscn"
INPUT_SCENE = "res://tests/remote/input_game.tscn"
INPUT_WORLD_SCENE = "res://tests/remote/input_world.tscn"
SILENT_SCENE = "res://tests/remote/silent_game.tscn"
# Longer than the engine's count of its frames takes, also where one frame takes 1.4 s.
SILENT_S = 4
# From when `status` tells how old the last log line of a healthy game is.
LONG_SILENCE_S = 5
MOST_SILENT_FRAMES = 31
# Presses that are further apart than a second are two events.
MARK_APART_S = 1.2
# The card of a watch says for 2 s that it noted a press.
CONFIRMED_S = 2.5
# Lets a watch hear the key of the person in a game without a window.
TEST_PERSON = "GUBBINS_PITWALL_TEST_PERSON"
# The waits of silent_game.gd that the engine shows, in the order in which they began. Two are for one signal.
WAITS = ["/root/SilentGame: door_opened (2 waits)", "/root/SilentGame/Running: timeout, N s left", "/root/SilentGame/Stopped: timeout, the timer is stopped",
         "/root/SilentGame/Held: timeout, N s left, the timer is paused", "a tween: finished", "SceneTree: node_configuration_warning_changed"]
# These begin again in each frame, so their order is that of the last frame.
FRAME_WAITS = {"SceneTree: process_frame", "SceneTree: physics_frame"}
# Values, and turns with and without a record. Enough steps that the mean of each is known to about a microsecond.
COST_VALUES = (1, 16)
COST_TURNS = 14
COST_STEPS = 180
MODERN = "2026-07-28"
# Longer than any answer takes, also on a busy machine: every wait ends as soon as what it waits for comes.
HUNG_S = 90.0
# No part keeps one pitwall program for longer.
GAME_LIMIT_S = 600.0
# What the flood of a game prints before its event is read: a third of it has the word that the watch looks for.
FLOOD_LINES = 600
# The messages that a game keeps (LogRing::MOST_ENTRIES).
MOST_MESSAGES = 2_000
# How a refusal begins where the main thread did not begin the call in 2 s.
NOT_BEGUN = "not_answering: The game's main thread has not answered for "
# With the lifeline of the agent that started it, the waiting calls of two agents have every connection that a game takes.
# One agent alone cannot: it needs two calls more, and Pitwall takes 8 from it at a time.
OWN_WAITING, OTHER_WAITING = 4, 3
STEP_FRAMES = 7
# The four parts of the drawn game's window. The first one changes at each COLOUR_TICKS physics frames.
FIRST_COLOURS = ((255, 0, 0), (255, 255, 0))
OTHER_COLOURS = ((0, 200, 40), (10, 30, 240), (128, 128, 128))
COLOUR_TICKS = 20
VIEW = (1200, 800)
# Rounding alone moves a value by one.
MOST_COLOUR_FAULT = 1
# How the scene tells the number of a frame in two parts of its colour, as `_count_frame` in cover_game.gd writes it.
COUNTS_IN_A_PART = 64
COUNT_STEP = 4
# The work of the shader with a known load. A fast graphics card needs some tenths of a millisecond for it. In the Compatibility
# renderer the time of the card hides about half a millisecond, so there the work is many times that.
LOAD_LOOPS = 400
LOAD_LOOPS_COMPATIBILITY = 20000
# In percent: above it, other programs make the times of a known load too uneven to judge.
MOST_OTHER_LOAD = 10


class Checks:
    def __init__(self) -> None:
        self.failed = 0
        self.passed = 0

    @contextlib.contextmanager
    def part(self, name: str) -> Iterator[None]:
        """Prints the checks of a part after it. Without a check it did not run, and that is a fault."""
        failed, passed = self.failed, self.passed
        yield
        if (failed, passed) == (self.failed, self.passed):
            self.expect(False, f"the part {name} makes a check")
        failed, passed = self.failed - failed, self.passed - passed
        print(f"{name}: {passed} of {passed + failed} checks passed.", flush=True)

    def expect(self, condition: bool, what: str, seen: object = "") -> None:
        if condition:
            self.passed += 1
        else:
            self.failed += 1
            print(f"FAIL: {what}. Seen: {seen}")


def card_arguments(options: argparse.Namespace) -> list[str]:
    """The arguments with which the engine draws on the card of `--gpu-index`."""
    return [] if options.gpu_index is None else ["--gpu-index", str(options.gpu_index)]


def add_card_option(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--gpu-index", type=int, help="the graphics card of the parts that draw, as the engine counts them (default: the engine chooses)")


def drawn_launcher(options: argparse.Namespace, method: str, thread: str = "safe") -> str:
    """How Pitwall starts a game that draws with the renderer `method`."""
    return " ".join((f'"{options.godot}"', "--xr-mode off --rendering-method", method, "--render-thread", thread, *card_arguments(options)))


class Client:
    """The pitwall program, as an agent's client starts it. It ends with the `with` block."""

    def __init__(self, options: argparse.Namespace, *more: str) -> None:
        self.process = subprocess.Popen(
            [options.pitwall, "--project", str(options.project), "--godot", options.godot, *more],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8",
            # Each game that it starts gets this too, and quits by itself before anything ends it by force.
            env=time_limit.environment(GAME_LIMIT_S))
        self.last_id = 0
        self.answers: dict[int, dict] = {}
        self.lines: queue.Queue[str] = queue.Queue()
        self.strays: list[str] = []
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self) -> None:
        for line in self.process.stdout:
            self.lines.put(line)

    def __enter__(self) -> "Client":
        return self

    def __exit__(self, *_: object) -> None:
        self.process.stdin.close()
        self.process.wait(HUNG_S)

    def send(self, method: str, **parameters: object) -> int:
        """Sends a request and gives its number."""
        self.last_id += 1
        meta = {"io.modelcontextprotocol/protocolVersion": MODERN, "io.modelcontextprotocol/clientCapabilities": {}}
        message = {"jsonrpc": "2.0", "id": self.last_id, "method": method, "params": {"_meta": meta, **parameters}}
        self.process.stdin.write(json.dumps(message) + "\n")
        self.process.stdin.flush()
        return self.last_id

    def answer(self, number: int) -> dict:
        """The answer to the request `number`. Those to other requests are kept."""
        while number not in self.answers:
            line = self.lines.get(timeout=HUNG_S)
            try:
                reply = json.loads(line)
            except ValueError:
                self.strays.append(line)
                continue
            self.answers[reply.get("id")] = reply
        return self.answers.pop(number)

    def ask(self, method: str, **parameters: object) -> dict:
        return self.answer(self.send(method, **parameters))

    def begin(self, tool: str, **arguments: object) -> int:
        """Begins a call that `end` waits for."""
        return self.send("tools/call", name=tool, arguments=arguments)

    def call(self, tool: str, **arguments: object) -> tuple[bool, str]:
        """Asks again where the answer says so: the game's main thread had no processor time, and did not begin the call."""
        deadline = time.monotonic() + HUNG_S
        good, text = self.end(self.begin(tool, **arguments))
        while not good and text.startswith(NOT_BEGUN) and time.monotonic() < deadline:
            print(f"The game was too busy to begin `{tool}` {arguments}. Asked again.")
            good, text = self.end(self.begin(tool, **arguments))
        return good, text

    def end(self, number: int) -> tuple[bool, str]:
        """Whether the call went well, and its text."""
        result = self.answer(number).get("result", {})
        return not result.get("isError", True), "".join(part.get("text", "") for part in result.get("content", []))

    def picture(self, **arguments: object) -> tuple[str, str, bytes]:
        """The text, the type and the file of a picture. Both are empty where none came."""
        return self.picture_of("inspect", view="screenshot", **arguments)

    def picture_of(self, tool: str, **arguments: object) -> tuple[str, str, bytes]:
        content = self.answer(self.begin(tool, **arguments)).get("result", {}).get("content", [])
        text = "".join(part.get("text", "") for part in content)
        image = next((part for part in content if part["type"] == "image"), {})
        return text, image.get("mimeType", ""), base64.b64decode(image.get("data", ""))

    def event_picture(self, game: str, number: int) -> tuple[str, str, bytes]:
        """The text, the type and the file of the picture of an event, as `picture` gives them."""
        return self.picture_of("figures", action="events", game=game, number=number, picture=True)

    def node_value(self, game: str, path: str, name: str) -> str:
        """What the property `name` of the node `path` reads now, or "none" where it cannot be read."""
        found = re.search(rf"^  {name} = (.*)$", self.call("inspect", game=game, view="node", path=path, properties=[name])[1], re.MULTILINE)
        return found.group(1) if found else "none"

    def start(self, *arguments: str, headless: bool = True) -> str:
        """Starts the small game and gives its id."""
        good, text = self.call("session", action="start", scene=SCENE, headless=headless, args=list(arguments))
        if not good:
            raise SystemExit("The game did not start:\n" + text)
        return text.split(":", 1)[0]

    def stop(self) -> tuple[bool, str]:
        """Stops the only game, which may take as long as a busy machine needs. Where it does not quit, the text says so."""
        return self.call("session", action="stop", wait_s=50)

    def output(self, game: str, match: str) -> str:
        """The entries with `match`, once there is one."""
        good, text = self.call("logs", game=game, kinds=["output"], match=match, wait_s=50, max_chars=40000)
        if not good or "\n" not in text:
            raise SystemExit(f"The output {match!r} of {game} did not come:\n{text}")
        return text

    def process_id(self, game: str) -> int:
        return int(re.search(r"process (\d+)", self.output(game, "process ")).group(1))

    def last_tick(self, game: str) -> int:
        return int(re.findall(r"tick (\d+)", self.output(game, "tick "))[-1])

    def is_full(self, game: str) -> bool:
        """Whether calls that wait have every connection of the game: two calls in turn get none. One is not enough,
        because the game may not have seen yet that an earlier call left."""
        deadline = time.monotonic() + HUNG_S
        refused = 0
        while refused < 2 and time.monotonic() < deadline:
            status = self.call("session", action="status", game=game)[1]
            refused = refused + 1 if f"{game}: busy." in status else 0
        return refused == 2


def runs(process_id: int) -> bool:
    if sys.platform == "win32":
        listed = subprocess.run(["tasklist", "/FI", f"PID eq {process_id}", "/NH", "/FO", "CSV"], capture_output=True, text=True)
        return f'"{process_id}"' in listed.stdout
    try:
        stat = Path(f"/proc/{process_id}/stat").read_text(encoding="utf-8")
    except OSError:
        return False
    return stat[stat.rfind(")") + 2] != "Z"


def ends(process_id: int) -> bool:
    deadline = time.monotonic() + HUNG_S
    while time.monotonic() < deadline:
        if not runs(process_id):
            return True
        time.sleep(0.5)
    return False


def check_play(checks: Checks, client: Client, options: argparse.Namespace) -> None:
    tools = [tool["name"] for tool in client.ask("tools/list")["result"]["tools"]]
    checks.expect(tools == ["session", "inspect", "logs", "watch", "performance", "figures", "input", "guide"], "the program offers its tools", tools)
    game = client.start("--level=2", "two words")
    checks.expect(game.startswith("pitwall-game-"), "the game has the name of its scene", game)
    good, status = client.call("session", action="status")
    checks.expect(good and f"{game}: running" in status and "(PitwallGame)" in status and "by this server" in status,
                  "status finds the game", status)
    checks.expect("--level=2 two words" in client.output(game, "arguments"), "the game has its arguments", client.output(game, "arguments"))
    good, logs = client.call("logs")
    checks.expect(good and "script error" in logs and "_plant_script_error (res://tests/remote/pitwall_game.gd:" in logs
                  and "tick" not in logs, "the error comes with its stack, and no output", logs)

    good, paused = client.call("session", action="pause")
    checks.expect(good and "paused by an agent" in paused and "PitwallGame/Always" in paused,
                  "a pause names what goes on", paused)
    before = client.last_tick(game)
    time.sleep(0.3)
    checks.expect(client.last_tick(game) == before, "a paused game stands still", client.last_tick(game))
    good, stepped = client.call("session", action="step", frames=STEP_FRAMES)
    checks.expect(good and "paused by an agent" in stepped, "a step ends in a pause", stepped)
    checks.expect(client.last_tick(game) == before + STEP_FRAMES, "a step runs as many physics frames as asked",
                  (before, client.last_tick(game)))
    long_step = client.begin("session", action="step", frames=600)
    client.output(game, f"tick {before + STEP_FRAMES + 5}")
    good, paused = client.call("session", action="pause")
    good_step, stepped = client.end(long_step)
    before = client.last_tick(game)
    time.sleep(0.3)
    checks.expect(good and "paused by an agent" in paused and client.last_tick(game) == before, "a pause ends a step", paused)
    checks.expect(good_step and " of 600 physics frames ran, because" in stepped, "and the step says how far it came", stepped)
    good, resumed = client.call("session", action="resume")
    checks.expect(good and ": running" in resumed, "the game goes on", resumed)
    good, refused = client.call("session", action="step")
    checks.expect(not good and refused.startswith("bad_value"), "a step needs a pause", refused)

    process_id = client.process_id(game)
    with Client(options) as other:
        waiting = [(agent, agent.begin("logs", game=game, match="never printed", wait_s=50))
                   for agent, count in ((client, OWN_WAITING), (other, OTHER_WAITING)) for _ in range(count)]
        checks.expect(client.is_full(game), "the calls that wait have every connection")
        status_waits = client.begin("session", action="status", game=game, wait_s=50)
        good, stopped = client.stop()
        checks.expect(good and "ended, exit code 0" in stopped and not runs(process_id), "stop lets a busy game quit", stopped)
        good, status = client.end(status_waits)
        checks.expect(good and re.search(rf"{game}: ended \d+ s ago, exit code 0\.", status) is not None, "a wait of `status` ends with the game, and has its exit code", status)
        ended = [agent.end(number)[1] for agent, number in waiting]
    checks.expect(all("It ended during this call." in text for text in ended), "and the calls that waited end", ended)
    good, logs = client.call("logs", game=game)
    checks.expect(good and f"{game}: ended" in logs and "script error" in logs and "_plant_script_error" in logs,
                  "the log of the ended game is there", logs)
    good, none = client.call("logs")
    checks.expect(not good and none.startswith("no_game") and game in none, "and is not guessed", none)


def check_hang(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    game = client.start("--hang")
    process_id = client.process_id(game)
    began = time.monotonic()
    good, text = client.call("session", action="status", wait_s=50)
    checks.expect(good and "not_answering" in text and re.search(r"Waited \d+ of 50 s\.", text) is not None and time.monotonic() - began < 45,
                  "a wait of `status` ends when the game hangs", text)
    client.output(game, "tick 120 ")
    time.sleep(0.5)
    for tool, arguments, wanted in (("session", {"action": "status"}, "not_answering"), ("logs", {}, "script error")):
        good, text = client.call(tool, **arguments)
        # Only the game's own link knows that time, so the answer did not wait for the main thread.
        checks.expect(good and wanted in text and " s, because the main thread does not answer" in text,
                      f"`{tool}` answers while the game hangs", text)
    good, text = client.call("session", action="status", waits=True)
    checks.expect(good and re.search(r"not_answering, process frame \d+, no frame for at least \d+ s, ", text) is not None and re.search(r"last log line came \d+ s ago", text) is not None,
                  "a game that hangs says for how long", text)
    checks.expect(text.count("not known, because the main thread does not answer.") == 2 and ("windows of the system: not known here. Such a window, as `OS.alert` opens one, may be the reason." in text) == (sys.platform != "win32"),
                  "and what cannot be known", text)
    good, stopped = client.call("session", action="stop")
    checks.expect(good and " s, and was ended by force" in stopped and not runs(process_id), "a game that hangs is ended", stopped)
    good, logs = client.call("logs", game=game)
    checks.expect(good and " by force" in logs.splitlines()[0] and "exit code" not in logs.splitlines()[0],
                  "and its log says how", logs)


def check_crash(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    game = client.start("--crash")
    began = time.monotonic()
    good, text = client.call("session", action="status", game=game, wait_s=50)
    checks.expect(good and re.search(rf"{game}: (?:ended|crashed)\b", text) is not None and time.monotonic() - began < 45, "a wait of `status` ends when the game crashes", text)
    game = client.start("--crash")
    deadline = time.monotonic() + HUNG_S
    states: list[str] = []
    # One of these calls is under way when the link closes. It waits until the process is gone too.
    while states[-1:] != ["ended"] and time.monotonic() < deadline:
        states.append(re.search(rf"{game}: (\w+)", client.call("session", action="status")[1]).group(1))
    checks.expect(set(states) <= {"running", "crashed", "ended"} and states[-1] == "ended", "each `status` until the end of a crash knows the state", sorted(set(states)))
    good, logs = client.call("logs", game=game)
    checks.expect(good and "exit code" in logs.splitlines()[0] and "exit code 0" not in logs.splitlines()[0]
                  or sys.platform != "win32", "a crash has its exit code", logs)
    checks.expect(good and "planted crash" in logs and "_plant_script_error" in logs, "a crash is in the logs", logs)


def check_inspect(checks: Checks, client: Client, options: argparse.Namespace) -> None:
    game = client.start("--crowd")
    path = "/root/PitwallGame"
    good, text = client.call("inspect", view="tree")
    checks.expect(good and "\n  PitwallGame (Node) res://tests/remote/pitwall_game.gd, 103 children\n" in text and "Person0_0 " in text
                  and len(text) <= 8000, "the tree starts at the root and stays small", text)
    names: list[str] = []
    good, page = client.call("inspect", view="tree", depth=32, max_chars=40000)
    print("inspect:", page.splitlines()[0])
    while good:
        names += [line.split()[0] for line in page.splitlines()[1:]]
        cursor = re.search(r"next=(\w+-\d+)", page.splitlines()[0])
        if cursor is None:
            break
        good, page = client.call("inspect", view="tree", cursor=cursor.group(1), max_chars=40000)
    crowd = [name for index in range(100) for name in (f"Crowd{index}", *(f"Person{index}_{one}" for one in range(99)))]
    checks.expect([name for name in names if name.startswith(("Crowd", "Person"))] == crowd, "10,000 nodes come in pages without a loss",
                  len(names))
    good, text = client.call("inspect", view="tree", path=f"{path}/Crowd7", depth=1, find="person7_1?")
    checks.expect(good and [line.split()[0] for line in text.splitlines()[1:]] == [f"{path}/Crowd7/Person7_{one}" for one in range(10, 20)],
                  "a search finds by name", text)
    for find, count in (("group:people", 9900), ("class:PitwallGame", 1), ("class:Node3D", 10000)):
        good, text = client.call("inspect", view="tree", find=find)
        checks.expect(good and f" {count} node" in text.splitlines()[0], f"a search finds {find}", text.splitlines()[0])

    good, text = client.call("inspect", view="node", path="PitwallGame")
    for part in (f"{path} (Node), 103 children", "Script: res://tests/remote/pitwall_game.gd (PitwallGame)",
                 "Scene: res://tests/remote/pitwall_game.tscn", "api_key = <secret>", "(1000 characters)",
                 "(1000000 values)", '"password": <secret>', '"home": (1.0, 2.0)', f'"self": <Node {path}>', "[1, [2, [... 2 values]]]",
                 f"scored -> <Node {path}>._on_scored"):
        checks.expect(good and part in text, f"a node shows {part}", text)
    checks.expect("swordfish" not in text and "process_mode" not in text, "and no secret and no default", text)
    checks.expect("Viewport::" not in text, "and no connection of the engine to itself", text)
    good, text = client.call("inspect", view="node", path=f"{path}/Crowd7/Person7_3", properties=["position:x", "visible", "nothing", "rotation:w", "positon:x"])
    checks.expect(good and "position:x = 0.0" in text and "visible = true" in text and "nothing: the node has no such property" in text,
                  "a node gives the properties that are asked", text)
    checks.expect("rotation:w: the node has no such property" in text and "positon:x: the node" in text, "a wrong part of a property is told", text)
    for properties in ([], ["text"]):
        good, text = client.call("inspect", view="node", path=f"{path}/Entry", properties=properties)
        checks.expect(good and "text = <secret>" in text and "swordfish" not in text, "a hidden entry stays hidden", text)
    good, text = client.call("inspect", view="node", path=f"{path}/Fleeting")
    checks.expect(not good and text.startswith("not_found") and "The game freed the node" in text, "a node may end as it is read", text)
    good, text = client.call("inspect", view="node", path=f"{path}/Crowd7/Nobody")
    checks.expect(not good and text.startswith("not_found") and f"{path}/Crowd7, with the children Person7_0" in text,
                  "a wrong path names what is near", text)
    with Client(options, "--allow-picture") as seeing:
        good, text = seeing.call("inspect", view="screenshot")
        checks.expect(not good and text.startswith("no_picture"), "a game without a window has no picture", text)
    good, text = client.stop()
    checks.expect(good and "ended, exit code 0" in text, "the game ends", text)


def watched(property: str, path: str = "WatchGame", **limits: float) -> dict[str, object]:
    return {"path": path, "property": property, **limits}


# What the record of watch_game.gd says of its first 50 ticks, by the value that is watched. Each step that a line names is
# the tick in which the game plants the fault.
WATCHED: list[tuple[dict[str, object], list[str]]] = [
    (watched("tick"), ["smallest 1 (step 1), largest 50 (step 50), mean 25.5"]),
    (watched("spike", min=0, max=5), ["smallest -3 (step 20), largest 9.5 (step 11), mean 1.35",
                                      "  OUT OF RANGE in 4 of 50 steps: 10 to 12 (worst 9.5), 20 (-3)"]),
    (watched("odd"), ["always 0.5", "  not a number or infinite in 2 steps: 14 to 15 (worst not a number)"]),
    (watched("push", max=5), ["x: smallest 3 (step 1), largest 30 (step 25), mean 3.54", "y: smallest 4 (step 1), largest 40 (step 25), mean 4.72",
                              "z: always 0", "length: smallest 5 (step 1), largest 50 (step 25), mean 5.9", "  OUT OF RANGE in 1 of 50 steps: 25 (50)"]),
    (watched("push:y", max=100), ["smallest 4 (step 1), largest 40 (step 25), mean 4.72", "  never out of range"]),
    (watched("mixed"), ["always 1", "no such property, or of another type, in 2 steps: 27 to 28"]),
    (watched("deferred"), ["always 1"]),
    (watched("timed"), ["always 1"]),
    (watched("tweened"), ["always 1"]),
    (watched("position:x", "WatchGame/Guest"), ["smallest 0 (step 1), largest 7 (step 35), mean 2.488889", "no node in 5 steps: 30 to 34",
                                                "another node with this path from step 35"]),
    (watched("position:x", "WatchGame/Walker"), ["always 0", "the node is now /root/WatchGame/Runner"]),
    (watched("position:x", "WatchGame/Late"), ["always 2", "no node in 44 steps: 1 to 44"]),
    (watched("position:x", "WatchGame/Nobody", min=1), ["no value came", "no node in 50 steps: 1 to 50"]),
    (watched("tint:r"), ["always 1"]),
    # Out of the tree and back again: the same node.
    (watched("position:x", "WatchGame/Diver"), ["always 3", "no node in 3 steps: 16 to 18"]),
    # Reading it ends the node.
    (watched("value", "WatchGame/Cage/Trap"), ["always 5", "no node in 28 steps: 23 to 50"]),
]


# The same for a record of the ticks 81 to 85.
WATCHED_LATER: list[tuple[dict[str, object], list[str]]] = [
    (watched("is_even"), ["smallest 0 (step 1), largest 1 (step 2), mean 0.4"]),
    (watched("tint"), ["r: always 1", "g: always 1", "b: always 1", "a: always 1"]),
    (watched("quaternion", "WatchGame/Guest"), ["x: always 0", "y: always 0", "z: always 0", "w: always 1"]),
    # A 32-bit number is not quite 0.9, and stands on the limit.
    (watched("scale:x", "WatchGame/Guest", min=0.9, max=1), ["always 0.9", "  never out of range"]),
    (watched("fading"), ["smallest 81 (step 1), largest 83 (step 3), mean 82", "no such property, or of another type, in 2 steps: 4 to 5"]),
]


def figures_of(record: list[tuple[dict[str, object], list[str]]]) -> str:
    return "\n".join(line for value, lines in record for line in (named(value), *("  " + one for one in lines)))


def check_watch(checks: Checks, client: Client, options: argparse.Namespace) -> None:
    good, text = client.call("session", action="start", scene=WATCH_SCENE, headless=True)
    checks.expect(good and "paused by the game itself" in text, "the game of the record starts paused", text)

    def listeners() -> str:
        return client.call("inspect", view="node", path="WatchGame", properties=["listeners"])[1].rsplit(" ", 1)[-1]

    checks.expect(listeners() == "0", "a game without a record has nothing at its physics frames", listeners())
    good, text = client.call("watch", action="read")
    checks.expect(not good and text.startswith("not_found"), "a game without a record says so", text)
    for value, code in ((watched("tick", "Nobody"), "not_found"), (watched("nothing"), "not_found"), (watched("api_key"), "not_allowed"),
                        (watched("name"), "bad_value"), (watched("lights"), "bad_value"), (watched("multiplayer"), "bad_value"), (watched("tint", max=1), "bad_value"), (watched("tick", min=2, max=1), "bad_value"),
                        (watched("transform", "WatchGame/Guest"), "bad_value")):
        good, text = client.call("watch", action="start", values=[value])
        checks.expect(not good and text.startswith(code), f"a record of {value} is refused", text)
    checks.expect("such as transform:origin" in text, "and the refusal names a part", text)
    checks.expect(listeners() == "0", "a refused record leaves nothing behind", listeners())

    values = [value for value, _ in WATCHED]
    good, text = client.call("watch", action="start", values=values, steps=50, may_be_missing=True)
    checks.expect(good and "0 of 50 physics steps recorded. The game is paused" in text, "a record waits in a paused game", text)
    checks.expect(listeners() == "1", "a record has one listener", listeners())
    good, text = client.call("watch", action="start", values=values)
    checks.expect(not good and text.startswith("busy"), "a second record is refused", text)
    client.call("session", action="step", frames=20)
    good, text = client.call("watch", action="read")
    checks.expect(good and "20 of 50 physics steps recorded" in text, "a record tells how far it is", text.splitlines()[0])
    client.call("session", action="step", frames=60)
    good, text = client.call("watch", action="read", max_chars=40000)
    checks.expect(good and " 50 physics steps recorded, physics frames " in text and "2 of 4 values with a range left it. 1 value had steps with no finite number." in text, "the record ends by itself", text)
    print("watch:", text.splitlines()[0])
    checks.expect(text.split("\n", 1)[-1] == figures_of(WATCHED), "a record says what the game did", text)
    checks.expect(listeners() == "0", "a record that ended leaves nothing behind", listeners())
    good, text = client.call("watch", action="read", **{"from": 24, "to": 26}, max_chars=40000)
    rows = [line.split(" | ") for line in text.splitlines()[2:]]
    checks.expect(good and [(row[0].split(",")[0], row[1], row[4]) for row in rows] == [("24", "24", "3, 4, 0, 5"), ("25", "25", "30, 40, 0, 50"), ("26", "26", "3, 4, 0, 5")],
                  "a record gives the values of single steps", text)

    good, text = client.call("watch", action="read", **{"from": 3, "to": 2})
    checks.expect(not good and text.startswith("bad_value"), "steps that end before they begin are refused", text)
    client.call("watch", action="start", values=[value for value, _ in WATCHED_LATER], steps=5)
    client.call("session", action="step", frames=2)
    good, text = client.call("watch", action="read", **{"from": 3})
    checks.expect(good and "2 of 5" in text and "These steps are not recorded yet." in text, "steps that did not run yet are told", text)
    client.call("session", action="step", frames=3)
    good, text = client.call("watch", action="read")
    checks.expect(good and text.split("\n", 1)[-1] == figures_of(WATCHED_LATER), "a second record has the other kinds of values", text)

    # A paused `_process` runs on in no node, so this one needs a game that runs.
    client.call("session", action="resume")
    client.call("session", action="stop", wait_s=50)
    client.call("session", action="start", scene=WATCH_SCENE, headless=True, args=["--busy"])
    good, text = client.call("watch", action="start", values=[watched("drawn", min=0), watched("tick")], steps=120)
    checks.expect(good and re.search(r"WatchGame drawn, .*\n.*\n    never out of range\n  also changes between the steps, after \d+ of them\nWatchGame tick\n.*mean [\d.]+$", text) is not None,
                  "a value that `_process` changes is told, and is no fault", text)
    client.call("watch", action="start", values=[watched("tick")], steps=36000, wait_s=0)
    began = time.monotonic()
    good, text = client.call("watch", action="read", **{"from": 2, "to": 30})
    checks.expect(good and "The record goes on" in text and "Lines of the steps 2 to 30." in text and time.monotonic() - began < 45,
                  "steps are read as soon as they are there", text)
    good, text = client.call("watch", action="stop")
    checks.expect(good and " of 36000 physics steps recorded" in text and "goes on" not in text and listeners() == "0", "a record can be stopped", text)
    check_watch_of_two(checks, client, options)
    good, text = client.stop()
    checks.expect(good and "ended, exit code 0" in text, "the game of the record ends", text)

    client.call("session", action="start", scene=WATCH_SCENE, headless=True, args=["--reload"])
    client.call("watch", action="start", values=[watched("tick"), watched("position:x", "WatchGame/Diver")], steps=20)
    client.call("session", action="step", frames=20)
    good, text = client.call("watch", action="read")
    lost = ["  no node in 1 step: 5", "  another node with this path from step 6"]
    checks.expect(good and text.splitlines()[1:] == ["WatchGame tick", "  smallest 1 (step 1), largest 15 (step 20), mean 6.842105", *lost,
                                                     "WatchGame/Diver position:x", "  always 3", *lost], "a record goes on in the next scene", text)
    client.call("session", action="resume")
    client.stop()


def check_watch_of_two(checks: Checks, client: Client, options: argparse.Namespace) -> None:
    """One client records and waits, and another one sees and ends the same record."""
    with Client(options) as other:
        waits = client.begin("watch", action="start", values=[watched("tick")], steps=36000, wait_s=50)
        deadline = time.monotonic() + HUNG_S
        good, text = False, ""
        while "The record goes on" not in text and time.monotonic() < deadline:
            good, text = other.call("watch", action="read", wait_s=0)
        checks.expect(good and "The record goes on" in text, "another client sees the record", text)
        good, text = other.call("watch", action="start", values=[watched("tick")])
        checks.expect(not good and text.startswith("busy"), "and cannot replace it", text)
        good, text = other.call("watch", action="stop")
        checks.expect(good and "goes on" not in text, "but can stop it", text)
        good, waited = client.end(waits)
        checks.expect(good and waited.split("\n", 1)[-1] == text.split("\n", 1)[-1], "and the first client gets the same figures", waited)


def check_compare(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    """Runs of the same small game, whose corrected limit first shows in step 33, and whose noise begins in step 20."""
    values = [watched(name, "CompareGame") for name in ("gear", "speed", "way", "tick")]

    def run(*arguments: str, more: tuple[str, ...] = (), steps: int = 60, record: bool = True, **options: object) -> str:
        good, text = client.call("session", action="start", scene=COMPARE_SCENE, headless=True, paused=record, args=list(arguments), **options)
        if not good:
            raise SystemExit("The game to compare did not start:\n" + text)
        game = text.split(":", 1)[0]
        if record:
            client.call("watch", action="start", game=game, values=[*values, *(watched(name, "CompareGame") for name in more)], steps=steps)
            client.call("session", action="step", game=game, frames=steps)
        return game

    def compare(one: str, other: str, **more: object) -> tuple[bool, str]:
        good, text = client.call("watch", action="compare", game=one, **{"with": other}, **more)
        return good, text.replace(one, "ONE").replace(other, "OTHER")

    def end(*games: str) -> None:
        for game in games:
            client.call("session", action="stop", game=game)

    old, again, new = run(), run(), run("--corrected")
    good, text = compare(old, again)
    checks.expect(good and text.startswith("ONE and OTHER: exactly the same in all 60 steps that both have."), "two runs of the unchanged game are the same", text)
    good, text = compare(old, new)
    print("compare:", text)
    checks.expect(good and text.splitlines()[0].startswith("ONE and OTHER: the first difference is at step 33, in 2 of 4 values, with the tolerance of 0.001."), "a corrected value shows in the step in which it works", text)
    checks.expect("unless two runs of the unchanged game are the same up to this step" in text, "and the answer asks for two equal runs", text)
    checks.expect(text.splitlines()[1:] == ["Differ first, all in the same step (step: ONE | OTHER):",
                                            "  CompareGame speed", "    32: 4 | 4", "    33: 4 | 4.125  (differs by 0.125)",
                                            "  CompareGame way", "    32: 66 | 66", "    33: 70 | 70.125  (differs by 0.125)",
                                            "Differ later:", "  CompareGame gear", "    39: 4 | 4", "    40: 4 | 5",
                                            "The same in these steps:", "  CompareGame tick: exactly"], "with each value and the step before", text)
    good, text = compare(old, new, tolerance=1000)
    checks.expect(good and "is at step 40, in 1 of 4 values" in text and "CompareGame speed: not exactly, the largest difference is 2 (step 48)" in text,
                  "a tolerance is for numbers with a fraction, and tells how near they are", text)
    live = text.splitlines()[1:]
    good, text = compare(old, old)
    checks.expect(not good and text.startswith("bad_value") and "the same game" in text, "a game is not compared with itself", text)
    good, text = client.call("watch", action="compare", game=old)
    checks.expect(not good and "needs the id" in text, "and not with nothing", text)
    good, text = compare(old, "nobody-0000")
    checks.expect(not good and text.startswith("no_game"), "or with a game that is not there", text)
    client.call("session", action="stop", game=old)
    for one_ended in (True, False):
        good, text = compare(old, new, tolerance=1000)
        checks.expect(good and re.search(r" ONE ended \d+ s ago\. Its record is from its file\.", text) is not None and ("OTHER ended" in text) != one_ended
                      and text.splitlines()[1:] == live, "a record outlives its game" if one_ended else "and two games that ended are compared too", text)
        if one_ended:
            client.call("session", action="stop", game=new)
    good, text = client.call("watch", action="read", game=old)
    checks.expect(not good and text.startswith("game_ended"), "but only `compare` reads the record of a game that ended", text)
    end(again)
    crashed = run("--crash")
    client.call("session", action="step", game=crashed, frames=20)
    client.call("session", action="status", game=crashed, wait_s=20)
    good, text = compare(old, crashed)
    checks.expect(good and text.startswith("ONE and OTHER: exactly the same in all 60 steps") and "OTHER ended" in text, "a record that was full before a crash is left", text)

    short, other, noisy, noisy_again = run(steps=20), run(more=("noise",)), run("--noise", more=("noise",)), run("--noise", more=("noise",))
    good, text = compare(old, short)
    checks.expect(good and "exactly the same in all 20 steps that both have. ONE has 60 steps and OTHER has 20" in text, "a shorter record is compared as far as it goes", text)
    good, text = compare(old, other)
    checks.expect(not good and "have other values" in text, "records of other values are refused", text)
    good, text = compare(noisy, noisy_again)
    checks.expect(good and "is at step 20, in 1 of 5 values" in text, "two runs with random numbers differ from the step in which they begin", text)
    end(short, other, noisy, noisy_again)
    seeded, seeded_again, other_seed = (run("--noise", more=("noise", "early"), seed=seed) for seed in (7, 7, 8))
    good, text = compare(seeded, seeded_again)
    checks.expect(good and text.startswith("ONE and OTHER: exactly the same in all 60 steps"), "with one seed, random numbers are the same, also those of the first moment", text)
    good, text = compare(seeded, other_seed)
    checks.expect(good and "is at step 1, in 1 of 6 values" in text and "Differ later:\n  CompareGame noise" in text, "and another seed gives others", text)
    end(seeded, seeded_again, other_seed)

    pressed, silent = run(record=False), run("--120", record=False)
    good, text = compare(old, pressed)
    checks.expect(not good and "OTHER: This game has no record" in text, "a game without a record is named", text)
    for game in (pressed, silent):
        client.call("session", action="pause", game=game)
        client.call("watch", action="start", game=game, values=values, steps=60)
    good, text = compare(old, pressed)
    checks.expect(not good and text.startswith("busy") and "at step 0 of 60" in text, "and so is one whose record goes on", text)
    client.call("input", game=pressed, do=[{"wait": 9}, {"key": "Space", "steps": 5}])
    client.call("session", action="step", game=pressed, frames=60)
    client.call("session", action="step", game=silent, frames=60)
    good, text = compare(old, pressed)
    checks.expect(good and "From step 10, the runs got other inputs" in text and "the runs did not begin equal" in text, "other inputs and another beginning are told", text)
    good, text = compare(old, silent)
    checks.expect(not good and "120" in text and "not of the same time" in text, "other physics steps a second are refused", text)
    end(old, pressed, silent)


def told_text(client: Client, game: str, name: str, number: str) -> str:
    """The text of finding `number` that the game itself printed: of its button or of its script."""
    line = next(line for line in client.output(game, f"{name} #{number} ").splitlines() if f"{name} #{number} " in line)
    return json.loads(line.split(f"{name} #{number} ", 1)[1])


def check_moment(checks: Checks, _: Client, options: argparse.Namespace) -> None:
    # An agent of its own, because the part `figures` uses up the text that one gets in 5 minutes. Its games end with it.
    with Client(options) as client:
        check_moment_of(checks, client)


def check_moment_of(checks: Checks, client: Client) -> None:
    """What `before` tells of a game that makes an error, a long frame and a fall of a value again and again."""
    def start(argument: str) -> str:
        return client.call("session", action="start", scene=FIGURES_SCENE, headless=True, args=[argument])[1].split(":", 1)[0]

    game, flood = start("--moment"), start("--flood=1000")
    good, text = client.call("figures", action="before", game=game)
    checks.expect(not good and "nothing was recorded" in text and '"long_frames": true' in text, "without a watch nothing is recorded", text)
    client.call("figures", action="limits", game=game, set={"answer_chars": 20_000, "chars_in_5_min": 100_000})
    good, text = client.call("figures", action="watch", game=game, name="fall", when="value.power < 5",
                             values=[{"name": "power", "path": "/root/FiguresGame", "property": "power"}], long_frames=True)
    checks.expect(good, "a watch that records long frames begins", text)
    client.call("figures", action="watch", game=flood, name="red", on="log", match="red", severity="info")
    wait_for_flood(client, flood, MOST_MESSAGES + FLOOD_LINES)
    good, text = client.call("figures", action="before", game=flood)
    checks.expect(good and re.search(r"About \d+ older messages of this time went", text) is not None and "Long frames were not recorded" in text,
                  "the time before now says how many messages went", text)
    client.call("session", action="stop", game=flood)
    # Three moments, and the record of the first one.
    time.sleep(9.0)
    good, text = client.call("figures", action="before", game=game)
    told = re.findall(r"^(-[\d.]+) output #\d+: .*?Moment (\d+): error, long frame and fall came ([\d.]+), ([\d.]+), ([\d.]+) s before", text, re.MULTILINE)
    checks.expect(good and bool(told), "the time before now has the messages", text)
    if not told:
        return
    at, number, *ago = told[-1]
    wanted = [float(at) - float(one) for one in ago]
    error = re.search(rf"^(-[\d.]+) [a-z ]+ #\d+: .*?Moment {number} broke", text, re.MULTILINE)
    frames = [float(one) for one in re.findall(r"^(-[\d.]+) long frame .*slow_work", text, re.MULTILINE)]
    falls = [float(one) for one in re.findall(r"^(-[\d.]+) event #\d+ of fall began, worst value\.power 0", text, re.MULTILINE)]
    found = [float(error.group(1)) if error else 0.0, *(min(times, key=lambda time, one=one: abs(time - one), default=0.0) for times, one in zip((frames, falls), wanted[1:]))]
    checks.expect(all(abs(one - other) <= 0.3 for one, other in zip(found, wanted)) and found == sorted(found),
                  "an error, a long frame and a fall stand in their order, within 0.3 s", f"{found} instead of {wanted}\n{text}")
    times = [float(one) for one in re.findall(r"^(-?[\d.]+) ", text.split("What happened.", 1)[-1], re.MULTILINE)]
    checks.expect(times == sorted(times), "the whole list is in the order of time", text)
    event = re.search(r"event #(\d+) of fall began", text)
    good, text = client.call("figures", action="events", game=game, number=int(event.group(1)) if event else 1)
    checks.expect(good and "| value.power" in text and "Time from its begin in s:" in text and re.search(r"^0\.00 event #\d+ of fall began", text, re.MULTILINE) is not None,
                  "the record of an event has the list too", text)
    client.call("session", action="stop", game=game)


def check_person(checks: Checks, client: Client, options: argparse.Namespace) -> None:
    """A watch on the key that the person presses, in a game that takes each input itself."""
    def start(one: Client) -> str:
        return one.call("session", action="start", scene=FIGURES_SCENE, headless=True, args=["--person"])[1].split(":", 1)[0]

    game = start(client)
    good, text = client.call("figures", action="watch", game=game, name="odd", on="person")
    checks.expect(not good and "has no window" in text, "without a window nobody can press a key", text)
    client.call("session", action="stop", game=game)
    os.environ[TEST_PERSON] = "1"
    try:
        other = Client(options)
    finally:
        del os.environ[TEST_PERSON]
    with other:
        check_person_of(checks, other, start(other))


def check_person_of(checks: Checks, client: Client, game: str) -> None:
    def press(*keys: str) -> None:
        good, text = client.call("input", game=game, do=[{"key": key} for key in keys])
        checks.expect(good, f"the game gets {' and '.join(keys)}", text)

    def events() -> str:
        return client.call("figures", action="events", game=game)[1]

    good, text = client.call("figures", action="watch", game=game, name="odd", on="person", key="Ctrl+F9")
    checks.expect(not good and "Ctrl+F9 also reaches the action jump" in text and "F11" in text, "a key of an action is refused, with the free ones", text)
    good, text = client.call("figures", action="watch", game=game, name="odd", on="person", key="Shift+F11")
    checks.expect(not good and "Shift+F11 also reaches the action run" in text, "a key whose held key is one of an action is refused", text)
    good, text = client.call("figures", action="watch", game=game, name="odd", on="person", key="F99x")
    checks.expect(not good and "F99x is no key" in text, "a key that does not exist is refused", text)
    good, text = client.call("figures", action="watch", game=game, name="odd", on="person", names=["nodes"])
    checks.expect(good and "press F11 when something feels wrong" in text, "without `key` it takes the first free one", text)
    good, text = client.call("figures", action="watch", game=game, name="chord", on="person", key="Ctrl+Alt+F11")
    checks.expect(good and "press Ctrl+Alt+F11" in text, "another watch takes a key with others held", text)
    client.call("session", action="pause", game=game)
    press("Ctrl+F11")
    text = events()
    checks.expect("odd (person, F11): 0 events" in text and "chord (person, Ctrl+Alt+F11): 0 events" in text, "a press with other held keys marks nothing", text)
    press("F11", "F11")
    text = events()
    found = re.search(r"#(\d+) odd: .*2 times.*pressed F11 at [0-9:]{8}, scene res://\S+, camera \S+/Eye at ", text)
    checks.expect(found is not None and "chord (person, Ctrl+Alt+F11): 0 events" in text, "two quick presses are one event of the watch with that key", text)
    press("Ctrl+Alt+F11")
    text = events()
    checks.expect("chord (person, Ctrl+Alt+F11): 1 event" in text and "odd (person, F11): 2 events" in text, "the key with others held marks for its own watch", text)
    time.sleep(MARK_APART_S)
    press("F11")
    text = events()
    checks.expect("odd (person, F11): 3 events" in text and len(re.findall(r"^#\d+ odd: ", text, re.MULTILINE)) == 1, "a later press is an event of its own", text)
    good, text = client.call("figures", action="events", game=game, number=int(found.group(1)) if found else 1)
    checks.expect(good and re.search(r"^0\.00 event #\d+ of odd.*pressed F11", text, re.MULTILINE) is not None, "the event has the list of what came around it", text)
    client.call("figures", action="unwatch", game=game)
    press("F11")
    text = events()
    checks.expect("odd (person, F11): 3 events, ended by you" in text, "after the end of the watch the key marks nothing", text)
    number = int(re.search(r"^  last #(\d+): ", text, re.MULTILINE)[1])
    text = client.call("figures", action="events", game=game, number=number)[1]
    checks.expect("the user did not allow pictures" in text, "without the permission an event says that it has no picture", text)
    good, text = client.call("figures", action="events", game=game, number=number, picture=True)
    checks.expect(not good and "--allow-picture" in text, "and none can be asked for", text)
    good, text = client.call("figures", action="events", game=game, picture=True)
    checks.expect(not good and "`number`" in text, "a picture needs the number of its event", text)
    client.call("session", action="stop", game=game)


def check_figures(checks: Checks, client: Client, options: argparse.Namespace) -> None:
    def start(*arguments: str) -> str:
        return client.call("session", action="start", scene=FIGURES_SCENE, headless=True, args=list(arguments))[1].split(":", 1)[0]

    def player(name: str, property_name: str) -> list[dict[str, str]]:
        return [{"name": name, "path": "Player", "property": property_name}]

    def size_of_body(text: str) -> int:
        return len(text.encode())

    game, flood, slow, goes = start("--secret"), start("--flood=1000"), start("--slow"), start("--player-goes")
    panel = start("--panel")

    # Figures.
    good, text = client.call("figures", action="figures", game=game)
    checks.expect(good and "frame (" in text and size_of_body(text) <= 4_000, "without names, the figures come in groups", text)
    checks.expect("heading" not in text and "graph" not in text, "only figures with a number are among them", text)
    good, text = client.call("figures", action="figures", game=game, names=["draw*"])
    checks.expect(good and "\ndraw_calls" in text and "\nfps" not in text, "a part of a name finds figures", text)
    good, text = client.call("figures", action="figures", game=game, names=["fps", "frame.mean", "gpu", "draw_calls", "nodes", "work.p99"], last_s=3)
    checks.expect(good and re.search(r"^fps: now \S+ fps, middle .* frames in 3\.\d s", text, re.MULTILINE) is not None, "a frame figure has every frame", text)
    checks.expect("gpu: now not measured." in text and "draw_calls: now not measured." in text and "\nNot measured: `gpu`, `draw_calls`, because the game has no window" in text, "a figure without a value says so, and why", text)
    checks.expect(re.search(r"^(nodes|work\.p99): .*\d+ values in ", text, re.MULTILINE) is not None and "worst 1 %" not in "".join(
        line for line in text.splitlines() if " values in " in line), "another figure has few values, and no share of them", text)
    good, text = client.call("figures", action="figures", game=game, names=["no_such_figure"])
    checks.expect(not good and "no_such_figure" in text, "an unknown figure is refused", text)

    # A condition over a node's value, and its record.
    good, text = client.call("figures", action="watch", game=game, name="low", when="value.hp < 10", values=player("hp", "health"), names=["frame.mean"])
    checks.expect(good and "It judges each frame" in text, "a watch on a node's value begins", text)
    good, text = client.call("figures", action="events", game=game, wait_s=20)
    found = re.search(r"#(\d+) low: ", text)
    checks.expect(good and found is not None and "worst value.hp " in text, "its event comes", text)
    client.call("figures", action="watch", game=game, name="always", when="value.one > 0", values=player("one", "always"))
    client.call("figures", action="watch", game=game, name="flips", when="value.flip > 0", values=player("flip", "flip"))
    client.call("figures", action="watch", game=game, name="errors", on="log", match="login", names=["draw_calls"])
    good, text = client.call("figures", action="watch", game=game, name="short", when="fps < 1 and gpu > 5", run_s=2)
    checks.expect(good and "Not measured: `gpu`," in text, "a watch on a figure without a value says so", text)
    time.sleep(6.0)
    good, text = client.call("figures", action="events", game=game, number=int(found.group(1)) if found else 1)
    checks.expect(good and re.search(r"^0\.\d\d \| |^-0\.\d\d \| ", text, re.MULTILINE) is not None and "| value.hp | frame.mean" in text, "an event has its record", text)
    found = re.search(r"#(\d+)", client.call("figures", action="events", game=game, name="errors")[1])
    good, text = client.call("figures", action="events", game=game, number=int(found.group(1)) if found else 1)
    checks.expect(good and "| draw_calls" in text and re.search(r" \| not measured$", text, re.MULTILINE) is not None and re.search(r" \| 0$", text, re.MULTILINE) is None, "the record of a message has no draw calls of a game without a window, and not 0", text)
    good, text = client.call("figures", action="events", game=game, name="always")
    checks.expect(good and "1 new event." in text and "flips" not in text, "the events of one watch come alone", text)
    good, text = client.call("figures", action="events", game=game, name="always", wait_s=1)
    checks.expect(good and "0 new events." in text, "and are not new again", text)
    good, text = client.call("figures", action="events", game=game)
    checks.expect("always (value.one > 0): 1 event," in text and "still true" in text, "a condition that stays true is one event", text)
    checks.expect(re.search(r"On hold for \S+ s: \d+ more came", text) is not None, "one that switches each frame is on hold, and counts on", text)
    checks.expect("times, the last" in text and "hunter2" not in text, "equal messages are one event, and a private value is gone", text)
    checks.expect("its time is over now" in text and size_of_body(text) <= 4_000, "the end of a watch is told", text)
    good, again = client.call("figures", action="events", game=game)
    checks.expect("its time is over now" not in again and "its time is over" in again, "and only once as new", again)

    # Limits.
    good, text = client.call("figures", action="limits", game=game, set={"answer_chars": 500})
    checks.expect(good and "answer_chars = 500" in text, "a limit changes", text)
    good, text = client.call("figures", action="events", game=game)
    checks.expect(good and size_of_body(text) <= 700 and "next=" in text, "an answer then has that length", text)
    client.call("figures", action="limits", game=game, set={"answer_chars": 4_000, "chars_in_5_min": 40_000})
    good, text = client.call("figures", action="limits", game=game, set={"answer_chars": 50_000})
    checks.expect(not good and "from 500 to 20000" in text, "a limit outside its range is refused", text)
    good, text = client.call("figures", action="limits", game=game, set={"no_limit": 1})
    checks.expect(not good and "no limit no_limit" in text, "an unknown limit is refused", text)

    # Another agent has its own watches, and they end with it.
    with Client(options) as other:
        good, text = other.call("figures", action="events", game=game)
        checks.expect(not good and "You have no watch" in text, "another agent does not see them", text)
        other.call("figures", action="watch", game=game, name="theirs", when="fps < 1")
        status = client.call("session", action="status")[1]
        checks.expect("theirs (fps < 1)" in status and "low (value.hp < 10)" in status and "us a frame" in status, "status lists the watches of every agent", status)
    time.sleep(1.0)
    status = client.call("session", action="status")[1]
    checks.expect("theirs" not in status and "low (value.hp < 10)" in status, "the watches of an agent end with it", status)

    # The person at the game sees the watches in Redline's panel, and ends them there.
    client.call("figures", action="watch", game=panel, name="hp", when="value.hp < 200", values=player("hp", "health"))
    time.sleep(1.5)
    seen = client.call("inspect", game=panel, view="node", path="/root/FiguresGame", properties=["watch_tip", "watch_line"])[1]
    line = re.search(r"watch_line.*?\((-?[\d.]+), (-?[\d.]+)\)", seen)
    checks.expect("hp (value.hp < 200)" in seen and line is not None, "the panel tells which watches run", seen)
    client.call("session", action="pause", game=panel)
    clicked = client.call("input", game=panel, do=[{"click": [float(part) for part in line.groups()] if line else [1, 1]}])[1]
    good, text = client.call("figures", action="events", game=panel, wait_s=5)
    checks.expect(good and "ended by the person at the game" in text, "a click on the panel's line ends them", clicked + "\n" + text)

    # 1,000 messages a frame, or what the disk can take.
    good, text = client.call("figures", action="watch", game=flood, name="red", on="log", match="red", severity="info")
    checks.expect(good, "a watch on the log begins", text)
    wait_for_flood(client, flood)
    good, text = client.call("figures", action="events", game=flood)
    checks.expect(good and "flood red" in text and re.search(r", \d{3,} times", text) is not None and size_of_body(text) < 2_000, "a flood of messages is one event", text)

    # Long frames.
    good, text = client.call("figures", action="watch", game=slow, name="long", on="long_frame", over_ms=40, names=["frame.mean"])
    checks.expect(good, "a watch on long frames begins", text)
    good, text = client.call("figures", action="events", game=slow, wait_s=30)
    checks.expect("slow_work" in text and " ms: " in text, "a long frame names its scope", text)

    # A node that goes, and another one at its place.
    # The text of all games counts together, and each game has a limit of its own for it.
    client.call("figures", action="limits", game=goes, set={"chars_in_5_min": 40_000})
    good, text = client.call("figures", action="watch", game=goes, name="gone", when="value.hp < 200", values=player("hp", "health"))
    checks.expect(good or "Player" in text, "a path without a node is refused with the nearest one", text)
    while not good:
        time.sleep(0.5)
        good, text = client.call("figures", action="watch", game=goes, name="gone", when="value.hp < 200", values=player("hp", "health"))
    seen = ""
    deadline = time.monotonic() + HUNG_S
    while "its node is gone for" not in seen and time.monotonic() < deadline:
        time.sleep(0.2)
        seen = client.call("figures", action="events", game=goes, name="gone")[1]
    checks.expect("its node is gone for" in seen, "the answer says that the node is gone", seen)
    found_again = re.compile(r"gone \(value.hp < 200\): ([2-9]|\d{2,}) events")
    deadline = time.monotonic() + HUNG_S
    while found_again.search(text := client.call("figures", action="events", game=goes, name="gone")[1]) is None and time.monotonic() < deadline:
        time.sleep(0.4)
    checks.expect(found_again.search(text) is not None, "the watch finds the new node", text)

    # The end.
    good, text = client.call("figures", action="unwatch", game=game)
    checks.expect(good and "ended" in text, "all watches end at once", text)
    status = client.call("session", action="status")[1]
    checks.expect("low (value.hp < 10)" not in status, "then status lists none", status)
    good, text = client.call("figures", action="events", game=game, name="low")
    checks.expect(good and "ended by you" in text, "their events stay", text)
    spent = ""
    for _ in range(60):
        good, spent = client.call("figures", action="figures", game=game)
        if not good:
            break
    checks.expect(not good and "chars_in_5_min" in spent, "the text of 5 minutes has a limit", spent)
    for one in (game, flood, slow, goes, panel):
        client.call("session", action="stop", game=one)


def check_experiment(checks: Checks, options: argparse.Namespace) -> None:
    with Client(options) as reader:
        tools = [tool["name"] for tool in reader.ask("tools/list")["result"]["tools"]]
        checks.expect("experiment" not in tools, "without the permission there is no tool that changes a game", tools)

    with Client(options, "--allow-change", "--change-minutes", "5") as client:
        def start(*arguments: str) -> str:
            return client.call("session", action="start", scene=CHANGE_SCENE, headless=True, args=list(arguments))[1].split(":", 1)[0]

        def keep(game: str, by: Client = client, **more: object) -> tuple[bool, str]:
            return by.call("experiment", action="try", game=game, measure=False, changes=[{"path": "/root/ChangeGame", **more}])

        def value(game: str, name: str) -> str:
            return client.node_value(game, "/root/ChangeGame", name)

        game, panel, closes = start(), start("--panel"), start("--ask-close")

        # Keep, and put back.
        good, text = client.call("experiment", action="try", game=game, measure=False, changes=[
            {"path": "/root/ChangeGame", "property": "speed", "value": 7}, {"path": "/root/ChangeGame", "property": "place:y", "value": 9.5},
            {"path": "/root/ChangeGame", "property": "tint", "value": "#ff0000"}])
        checks.expect(good and "3 values are changed by an experiment" in text and "speed: 5.0 -> 7.0" in text, "values are given, and the answer shows both", text)
        left = re.search(r"experiment, (\d+) s left", text)
        checks.expect(left is not None and 290 <= int(left.group(1)) <= 300, "without `keep_s` they stay as long as the user allows", text)
        seen = [value(game, name) for name in ("speed", "place", "tint")]
        checks.expect(seen == ["7.0", "(1.0, 9.5, 3.0)", "(1.0, 0.0, 0.0, 1.0)"], "the game has them", seen)
        good, text = client.call("figures", action="figures", game=game, names=["fps"])
        checks.expect("3 values are changed by an experiment" in text, "another tool says so too", text)
        good, text = client.call("experiment", action="undo", game=game)
        checks.expect(good and "each value is back" in text and "You ended it." in text, "undo ends it", text)
        seen = [value(game, name) for name in ("speed", "place", "tint")]
        checks.expect(seen == ["5.0", "(1.0, 2.0, 3.0)", "(1.0, 1.0, 1.0, 1.0)"], "and the game has its own values again", seen)
        checks.expect("changed by" not in client.call("session", action="status", game=game)[1], "then no answer speaks of it")

        # Refusals, which change nothing.
        good, text = client.call("experiment", action="try", game=game, measure=False, keep_s=301, changes=[{"path": "/root/ChangeGame", "property": "speed", "value": 7}])
        checks.expect(not good and value(game, "speed") == "5.0", "a longer time than the user allows is refused", text)
        for name, more, word in (("a text for a number", {"property": "speed", "value": "fast"}, "does not fit"), ("an unknown property", {"property": "sped", "value": 1}, "no property sped"),
                                 ("a private name", {"property": "api_key", "value": "x"}, "is private"), ("half a whole number", {"property": "most", "value": 2.5}, "no fraction")):
            good, text = keep(game, **more)
            checks.expect(not good and word in text and "hunter2" not in text, f"{name} is refused", text)
        good, text = keep(game, property="most", value=99)
        checks.expect("did not take the new value" in text, "a value that a setter refuses is told", text)
        good, text = client.call("experiment", action="try", game=game, measure=False, changes=[{"global": "no_such_wind", "value": 1, "back": 0}])
        checks.expect(not good and "no global shader parameter" in text, "an unknown global parameter is refused", text)

        for name, changes, word in (("one value twice", [{"property": "speed", "value": 7}, {"property": "speed", "value": 8}], "Two of the changes name"),
                                    ("a value and its part", [{"property": "place", "value": [4, 5, 6]}, {"property": "place:x", "value": 9}], "also alters")):
            text = client.call("experiment", action="try", game=game, measure=False, hold=True, changes=[{"path": "/root/ChangeGame", **change} for change in changes])[1]
            checks.expect(word in text and [value(game, "speed"), value(game, "place")] == ["5.0", "(1.0, 2.0, 3.0)"], f"{name} is refused, and the game has its own value", text)

        # Values whose setters reach further: a limit that cuts another value, one that ends the experiment, and a texture that nobody has set.
        both = [{"path": "/root/ChangeGame", "property": "health_limit", "value": 50}, {"path": "/root/ChangeGame", "property": "health", "value": 30}]
        client.call("experiment", action="try", game=game, measure=False, changes=both)
        text = client.call("experiment", action="undo", game=game)[1]
        checks.expect("each value is back" in text and [value(game, name) for name in ("health_limit", "health")] == ["100", "90"], "a value that a limit cut is whole again", text)
        for more in ({"measure": False}, {"measure": False, "hold": True}, {}):
            text = client.call("experiment", action="try", game=game, changes=[{"path": "/root/ChangeGame", "property": "speed", "value": 7}, {"path": "/root/ChangeGame", "property": "closes_by", "value": 1}], **more)[1]
            checks.expect("The game ends." in text and [value(game, name) for name in ("speed", "closes_by")] == ["5.0", "0"], f"a setter that closes the game ends the experiment, and all is back ({more})", text)
        good, text = keep(game, property="picture", value=CHANGE_TEXTURE)
        checks.expect(value(game, "has_picture") == "true", "a texture that nobody set gets one by its path", text)
        good, text = client.call("experiment", action="undo", game=game)
        checks.expect("each value is back" in text, "and is empty again", text)
        good, text = keep(game, property="shared:size:y", value=9)
        checks.expect(good, "a property of a resource is given", text)
        time.sleep(0.3)
        text = client.call("experiment", action="undo", game=game)[1]
        checks.expect("out of use" in text and value(game, "first_height") == "1.0", "a resource that the game put away still gets its own value", text)

        # A value that the game writes itself.
        good, text = keep(game, property="fog", value=0.75)
        good, text = client.call("experiment", action="undo", game=game)
        checks.expect("fog has a value that the game wrote" in text and value(game, "fog") == "0.25", "the game's own later value stays", text)
        good, text = client.call("experiment", action="try", game=game, changes=[{"path": "/root/ChangeGame", "property": "fog", "value": 0.75}])
        checks.expect("Not measured: the game writes" in text, "and is not measured", text)
        good, text = client.call("experiment", action="try", game=game, measure=False, hold=True, changes=[{"path": "/root/ChangeGame", "property": "fog", "value": 0.75}])
        time.sleep(0.5)
        checks.expect(value(game, "fog_before") == "0.75", "with hold, each frame has the changed value", value(game, "fog_before"))
        good, text = client.call("experiment", action="undo", game=game)
        checks.expect(value(game, "fog") == "0.25", "then the game has the value that it wrote last", text)

        # A measurement without a window.
        good, text = client.call("experiment", action="try", game=game, changes=[{"path": "/root/ChangeGame", "property": "speed", "value": 7}])
        checks.expect(good and "Cost of the change:" in text and "Graphics card: not measured" in text and re.search(r"Main thread: (no clear difference, )?[+-]\d", text) is not None,
                      "a measurement gives a cost, and none for a card that drew nothing", text)
        checks.expect(value(game, "speed") == "5.0", "and the value is back after it", value(game, "speed"))

        # Else the second turn takes the changed value for the game's own, and the answer says that all went back.
        good, text = client.call("experiment", action="try", game=game, changes=[{"path": "/root/ChangeGame", "property": "wear", "value": 2}])
        checks.expect("Not measured: the game did not take its own value of" in text and "did not take its own value again" in text and "and each value is back" not in text,
                      "a measurement ends where the game does not take its own value again", text)

        # One at a time, and it ends with its agent.
        with Client(options, "--allow-change") as other:
            keep(game, other, property="speed", value=8)
            good, text = keep(game, property="speed", value=9)
            checks.expect(not good and "another agent" in text, "two agents cannot change a game at the same time", text)
            good, text = client.call("experiment", action="undo", game=game)
            checks.expect(not good and text.startswith("busy"), "and one cannot end that of another", text)
        deadline = time.monotonic() + HUNG_S
        while value(game, "speed") != "5.0" and time.monotonic() < deadline:
            time.sleep(0.2)
        checks.expect(value(game, "speed") == "5.0", "the values are back after the agent is gone", value(game, "speed"))

        # Its time.
        client.call("experiment", action="try", game=game, measure=False, keep_s=1, changes=[{"path": "/root/ChangeGame", "property": "speed", "value": 7}])
        good, text = client.call("experiment", action="status", game=game, wait_s=20)
        checks.expect("each value is back" in text and value(game, "speed") == "5.0", "the values are back after the time", text)

        # The person at the game.
        keep(panel, property="speed", value=7)
        time.sleep(1.5)
        seen = client.call("inspect", game=panel, view="node", path="/root/ChangeGame", properties=["end_line"])[1]
        line = re.search(r"end_line.*?\((-?[\d.]+), (-?[\d.]+)\)", seen)
        client.call("session", action="pause", game=panel)
        client.call("input", game=panel, do=[{"click": [float(part) for part in line.groups()] if line else [1, 1]}])
        good, text = client.call("experiment", action="status", game=panel)
        checks.expect("The person at the game ended it" in text and value(panel, "speed") == "5.0", "a click on the panel's line ends it", seen + text)

        # A game that ends never keeps a value.
        keep(closes, property="speed", value=7)
        good, text = client.call("logs", game=closes, kinds=["output"], match="closes with", wait_s=30)
        checks.expect("closes with speed 5.0" in text, "as the window closes, the game has its own value before its nodes know", text)
        keep(game, property="speed", value=7)
        client.call("session", action="stop", game=game, wait_s=50)
        good, text = client.call("logs", game=game, kinds=["output"], match="leaves with")
        checks.expect("leaves with speed 5.0" in text, "as the game quits, too", text)
        client.call("session", action="stop", game=panel, wait_s=50)


def check_experiment_drawn(checks: Checks, options: argparse.Namespace) -> None:
    """What only a game with a picture shows: the cover keeps the picture still, and the cost is that of the shader's work.

    The regressions it catches: a frame of the changed game that comes through the cover, as the measurement begins, in its
    turns or as it ends; a picture with other colours or in another size than the game's own; a window without a cover; a
    change that stays without its card, or with one that covers the game or stays after the change; and
    a time of the graphics card that is not that of the change, such as in a minimised window that draws nothing."""
    cases = (("forward_plus", ()), ("forward_plus", ("--hdr", "--second-window")), ("mobile", ("--hdr",)), ("gl_compatibility", ("--second-window",)), ("forward_plus", ("stretched",)))
    with tempfile.TemporaryDirectory(prefix="pitwall-cover-") as folder:
        copy = argparse.Namespace(**vars(options))
        copy.project = Path(folder) / "project"
        shutil.copytree(options.project, copy.project)
        for method, arguments in cases:
            case = " ".join((method, *arguments))
            if options.case and case not in options.case:
                continue
            stretch = '[display]\n\nwindow/stretch/mode="canvas_items"\nwindow/size/window_width_override=1400\nwindow/size/window_height_override=900\n'
            (copy.project / "override.cfg").write_text(stretch if "stretched" in arguments else "", encoding="utf-8")
            with Client(copy, "--allow-change", "--allow-picture", "--launcher", drawn_launcher(options, method)) as client:
                check_cover(checks, client, case, [one for one in arguments if one.startswith("--")], options.keep)
        (copy.project / "override.cfg").write_text("", encoding="utf-8")
        for kind, method in itertools.product(("load", "busy"), ("forward_plus", "mobile", "gl_compatibility")):
            case = f"{kind} {method}"
            if options.case and case not in options.case:
                continue
            with Client(copy, "--allow-change", "--launcher", drawn_launcher(options, method)) as client:
                (check_known_load if kind == "load" else check_busy_card)(checks, client, case)


def other_part(file: bytes, colour: tuple[int, int, int]) -> tuple[float, float, float, float] | None:
    """The part of a picture that holds all pixels of another colour: its left, top, right and bottom edge, as shares of the picture."""
    width, height, rows = read_png(file)
    plain = bytes(colour) * width
    columns: set[int] = set()
    lines = []
    for y, row in enumerate(rows):
        others = [] if row == plain else [x for x in range(width) if max(abs(row[x * 3 + part] - colour[part]) for part in range(3)) > MOST_COLOUR_FAULT]
        if others:
            lines.append(y)
            columns.update((others[0], others[-1]))
    return (min(columns) / width, lines[0] / height, (max(columns) + 1) / width, (lines[-1] + 1) / height) if lines else None


def check_notice(checks: Checks, client: Client, game: str, case: str, keep: Path | None) -> None:
    """The card in the game while a change stays."""
    changes = [{"path": "/root/CoverGame", "property": "back", "value": "#ffe000"}]
    for end in ("undo", "its time"):
        client.call("experiment", action="try", game=game, measure=False, changes=changes, **({} if end == "undo" else {"keep_s": 2}))
        picture = client.picture(game=game)[2]
        if keep is not None:
            (keep / f"notice-{case.replace(' ', '_')}-{end.replace(' ', '_')}.png").write_bytes(picture)
        card = other_part(picture, (255, 224, 0))
        is_right = card is not None and abs(card[0] + card[2] - 1) < 0.02 and 0.1 < card[2] - card[0] < 0.6 and 0 <= card[1] and card[3] < 0.3
        checks.expect(is_right, f"{case}: a card stands at the top, in the middle, while a change stays", card)
        if end == "undo":
            client.call("experiment", action="undo", game=game)
        else:
            time.sleep(2.5)
        rest = other_part(client.picture(game=game)[2], (32, 64, 160))
        checks.expect(rest is None, f"{case}: after {end}, the game shows only its own picture", rest)


def check_person_drawn(checks: Checks, options: argparse.Namespace) -> None:
    """The cards of the watches on a key, in a game with a picture.

    The regressions it catches: a game that does not show that it is watched, a press that shows nothing, a card that
    stays as the watch ends, two cards that cover each other, a picture of the moment that misses or that shows a
    later frame, and one that is asked for only after the game had its picture made anew with the same key."""
    for case, arguments, method in (("plain", (), "forward_plus"), ("hdr", ("--hdr",), "mobile"), ("contrast", ("--high-contrast",), "forward_plus"), ("compatibility", (), "gl_compatibility"), ("counted", ("--count-frames",), "forward_plus"), ("counted compatibility", ("--count-frames",), "gl_compatibility"), ("remade", ("--hdr-on-key",), "forward_plus"), ("remade compatibility", ("--hdr-on-key",), "gl_compatibility")):
        if options.case and case not in options.case:
            continue
        with Client(options, "--allow-picture", "--launcher", drawn_launcher(options, method)) as client:
            game = client.call("session", action="start", scene=COVER_SCENE, args=list(arguments))[1].split(":", 1)[0]
            own = check_press_remakes if "--hdr-on-key" in arguments else check_press_counts if "--count-frames" in arguments else check_person_cards
            own(checks, client, game, case, options.keep)
            client.call("session", action="stop", game=game)


def marked_moment(client: Client, game: str, name: str, after: int) -> tuple[int, str, str, str, bytes]:
    """The newest event of the watch `name` with a number above `after`, once its picture is there: its number (0 for none) and text, then the picture as `event_picture` gives it."""
    until = time.monotonic() + 10
    number = 0
    while number <= after and time.monotonic() < until:
        listed = client.call("figures", action="events", game=game, name=name)[1]
        number = max(map(int, re.findall(rf"^(?:  \w+ )?#(\d+)(?: {name})?: ", listed, re.MULTILINE)), default=0)
    while "is not ready yet" in (said := client.call("figures", action="events", game=game, number=number)[1]) and time.monotonic() < until:
        time.sleep(0.1)
    return number, said, *client.event_picture(game, number)


def check_press_counts(checks: Checks, client: Client, game: str, case: str, keep: Path | None) -> None:
    """A game whose colour tells the number of each frame: the picture is of the last frame before the key, and not of one after it."""
    client.call("figures", action="watch", game=game, name="odd", on="person", key="F9")
    client.call("session", action="pause", game=game)
    client.call("input", game=game, do=[{"key": "F9"}])
    _, _, text, _, taken = marked_moment(client, game, "odd", 0)
    if keep is not None:
        (keep / f"person-{case}-moment.png".replace(" ", "_")).write_bytes(taken)
    wanted = client.node_value(game, "/root/CoverGame", "counted_at_key")
    if not taken or not wanted.isdecimal():
        checks.expect(False, f"{case}: the key gives a picture, and the game tells its frame", f"{len(taken)} bytes, and the key came after frame {wanted}. {text}")
        return
    low, high = (round(part / COUNT_STEP) for part in read_png(taken)[2][-1][:2])
    shown = low + high * COUNTS_IN_A_PART
    checks.expect(shown == int(wanted) % COUNTS_IN_A_PART**2, f"{case}: the picture of the moment is of the last frame before the key", f"frame {shown}, and the key came after frame {wanted}. {text}")


def check_press_remakes(checks: Checks, client: Client, game: str, case: str, keep: Path | None) -> None:
    """A game that has the engine make its picture anew with the key that marks the moment, as others go to full screen with one."""
    client.call("figures", action="watch", game=game, name="odd", on="person", key="F9")
    client.call("session", action="pause", game=game)
    before = client.picture(game=game)[2]
    client.call("input", game=game, do=[{"key": "F9"}])
    number, _, text, _, taken = marked_moment(client, game, "odd", 0)
    has_changed = "use_hdr_2d = true" in client.call("inspect", game=game, view="node", path="/root", properties=["use_hdr_2d"])[1]
    if keep is not None:
        for name, file in (("before", before), ("moment", taken)):
            (keep / f"person-{case}-{name}.png".replace(" ", "_")).write_bytes(file)
    checks.expect(has_changed, f"{case}: the game does its own work with the key")
    checks.expect(number > 0 and taken == before, f"{case}: the picture of the moment shows the last frame from before the key", text)


def check_person_cards(checks: Checks, client: Client, game: str, case: str, keep: Path | None) -> None:
    def card(name: str) -> tuple[tuple[float, float, float, float] | None, bytes]:
        file = client.picture(game=game)[2]
        if keep is not None:
            (keep / f"person-{case}-{name}.png".replace(" ", "_")).write_bytes(file)
        return other_part(file, (32, 64, 160)), file

    def watch(name: str, **more: object) -> None:
        good, text = client.call("figures", action="watch", game=game, name=name, on="person", **more)
        checks.expect(good, f"{case}: the watch {name} begins", text)

    watch("odd")
    one, asks = card("one")
    checks.expect(one is not None and abs(one[0] + one[2] - 1) < 0.02 and 0 <= one[1] and one[3] < 0.3, f"{case}: a card stands at the top, in the middle", one)
    client.call("session", action="pause", game=game)
    good, text = client.call("input", game=game, do=[{"key": "F9"}])
    noted, answer = card("noted")
    client.call("session", action="resume", game=game)
    checks.expect(good and noted is not None and answer != asks, f"{case}: after the press the card says so", text)
    number, said, text, kind, taken = marked_moment(client, game, "odd", 0)
    checks.expect("It has a picture of the last frame" in said, f"{case}: the event of the press says that it has a picture", said)
    checks.expect(("The renderer stopped the game for" in said) == (case == "compatibility"), f"{case}: and it tells a stop of the game only where there was one", said)
    if keep is not None:
        (keep / f"person-{case}-moment.png").write_bytes(taken)
    # The game stands still, so the picture of the moment is that of the card that still asks.
    checks.expect(kind == "image/png" and taken == asks, f"{case}: the picture of the moment shows the game and the card before the press", text)
    time.sleep(CONFIRMED_S)
    checks.expect(card("again")[1] == asks, f"{case}: and then it asks again")
    watch("other", key="Ctrl+Shift+F11")
    two = card("two")[0]
    checks.expect(one is not None and two is not None and two[1] == one[1] and two[3] - one[3] > (one[3] - one[1]) * 0.6, f"{case}: a second card stands below the first", two)
    asks = card("before-both")[1]
    client.call("session", action="pause", game=game)
    good, text = client.call("input", game=game, do=[{"key": "F9"}, {"key": "Ctrl+Shift+F11", "with": True}])
    client.call("session", action="resume", game=game)
    checks.expect(good, f"{case}: both keys go down in one frame", text)
    for name in ("odd", "other"):
        newer, _, text, _, taken = marked_moment(client, game, name, number)
        checks.expect(newer > number and taken == asks, f"{case}: of two keys at once, the press for {name} has the picture from before both", text)
    client.call("figures", action="unwatch", game=game, name="odd")
    left = card("left")[0]
    checks.expect(one is not None and left is not None and abs(left[1] - one[1]) < 0.01 and left[3] < two[3], f"{case}: the card that is left moves up", left)
    client.call("figures", action="unwatch", game=game)
    checks.expect(card("none")[0] is None, f"{case}: without a watch the game shows only its own picture")


def check_cover(checks: Checks, client: Client, case: str, arguments: list[str], keep: Path | None) -> None:
    game = client.call("session", action="start", scene=COVER_SCENE, args=arguments)[1].split(":", 1)[0]

    def seen(name: str) -> str:
        return client.node_value(game, "/root/CoverGame", name)

    time.sleep(0.5)
    before = int(seen("frames_read"))
    begun = client.call("experiment", action="try", game=game, wait_s=0, changes=[{"path": "/root/CoverGame", "property": "back", "value": "#ffe000"}])[1]
    if keep is not None:
        (keep / f"cover-{case.replace(' ', '_')}.png").write_bytes(client.picture(game=game)[2])
    checks.expect("The measurement runs, for at most " in begun, f"{case}: before the pace of the frames is known, only the limit is told", begun)
    text = client.call("experiment", action="status", game=game, wait_s=50)[1]
    time.sleep(0.5)
    print(f"cover: {case}: {text}")
    if "game_ended" in begun + text:
        checks.expect(False, f"{case}: the game runs through the measurement", client.call("logs", game=game)[1])
        return
    # No time of the graphics card: this game reads its windows in each frame, and the engine then renews none (`check_known_load`).
    checks.expect("Cost of the change" in text, f"{case}: the measurement comes to its end", begun + text)
    changes, read, flickers = int(seen("changes").replace(",", "")), int(seen("frames_read").replace(",", "")) - before, seen("flickers")
    # Each of the seven rounds changes the colour and changes it back, and the preparation does so once more.
    checks.expect(changes == 16 and read > 200, f"{case}: the game changed its colour behind the cover, and read what it showed", (changes, read))
    checks.expect(flickers == "[]", f"{case}: no frame shows anything else than the game's own colour, from before the start until after the end", flickers)
    check_notice(checks, client, game, case, keep)
    client.call("session", action="stop", game=game, wait_s=50)


def measure_loops(client: Client, game: str, case: str, loops: int) -> tuple[str, float | None, int | None]:
    """The answer for a shader with `loops` instead of none, its cost in milliseconds if that is clear, and the load of others in percent."""
    text = client.call("experiment", action="try", game=game, changes=[{"path": "/root/CoverGame/Back", "property": "material:shader_parameter/loops", "value": loops}])[1]
    print(f"{case}: {loops}: {text}")
    cost = re.search(r"Graphics card: \+([\d.]+) ms", text)
    used = re.search(r"graphics card then, and in the second before: (\d+) % on average", text)
    return text, float(cost[1]) if cost else None, int(used[1]) if used else None


def check_others_known(checks: Checks, case: str, others: list[int | None]) -> None:
    """Windows gives the load of other programs, also where a virtual display has the name of the graphics card."""
    checks.expect(sys.platform != "win32" or None not in others, f"{case}: the load of other programs is known", others)


def check_busy_card(checks: Checks, client: Client, case: str) -> None:
    """Beside another game that fills the graphics card, the answer says that the card was busy, and how much."""
    other = client.call("session", action="start", scene=COVER_SCENE, args=["--busy"])[1].split(":", 1)[0]
    game = client.call("session", action="start", scene=COVER_SCENE, args=["--load"])[1].split(":", 1)[0]
    text, _cost, others = measure_loops(client, game, case, LOAD_LOOPS)
    check_others_known(checks, case, [others])
    checks.expect(others is None or others > MOST_OTHER_LOAD and "The card was busy, so its times here are less exact." in text, f"{case}: the answer says that the card was busy", text)
    for one in (game, other):
        client.call("session", action="stop", game=one, wait_s=50)


def check_known_load(checks: Checks, client: Client, case: str) -> None:
    """Twice the work of a shader costs twice the time. That needs a quiet graphics card: on a busy one nothing is judged."""
    game = client.call("session", action="start", scene=COVER_SCENE, args=["--load"])[1].split(":", 1)[0]
    text = client.call("figures", action="figures", game=game, names=["gpu", "draw_calls"], last_s=1)[1]
    checks.expect("draw_calls: now not measured." in text and "\nNot measured: `gpu`, `draw_calls`, because the window of the game is minimised." in text, f"{case}: a minimised game has no old time of the graphics card, and says why", text)
    least = LOAD_LOOPS_COMPATIBILITY if "gl_compatibility" in case else LOAD_LOOPS
    _texts, costs, others = zip(*(measure_loops(client, game, case, loops) for loops in (least, 2 * least)))
    check_others_known(checks, case, list(others))
    if None in others or max(others) > MOST_OTHER_LOAD:
        print(f"{case}: NOT JUDGED: whether twice the work costs twice the time. That needs a quiet graphics card, and other programs used: {others} %")
    else:
        checks.expect(None not in costs and costs[0] > 0.05 and 1.7 < costs[1] / costs[0] < 2.3, f"{case}: twice the work of a shader costs the graphics card twice the time", costs)
    client.call("session", action="stop", game=game, wait_s=50)


def lines_told(client: Client, game: str) -> int:
    """How many lines the flood of `game` printed."""
    text = client.call("inspect", game=game, view="node", path="/root/FiguresGame", properties=["lines_told"])[1]
    found = re.search(r"lines_told\D*([\d,]+)", text)
    return int(found.group(1).replace(",", "")) if found else 0


def wait_for_flood(client: Client, game: str, lines: int = FLOOD_LINES) -> None:
    """Waits until the flood of `game` printed `lines` more. That takes a few frames, or seconds on a slow disk."""
    wanted = lines_told(client, game) + lines
    deadline = time.monotonic() + HUNG_S
    while lines_told(client, game) < wanted and time.monotonic() < deadline:
        time.sleep(0.2)


def check_performance(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    def start(*arguments: str) -> str:
        return client.call("session", action="start", scene=FINDINGS_SCENE, headless=True, args=list(arguments))[1].split(":", 1)[0]

    def held(game: str) -> list[str]:
        text = client.call("inspect", game=game, view="node", path="FindingsGame", properties=["is_held", "is_view_active"])[1]
        return re.findall(r"^\s*(?:is_held|is_view_active)\b\W*(\w+)", text, re.MULTILINE)

    # Four games at once, because each waits for the rules most of its time.
    alone, first, later = start("--cycles=2"), start("--cycles=0", "--view"), start("--cycles=0", "--view-hides=4")
    slow = start("--rewrite")
    client.call("performance", action="findings", game=slow, wait_s=0)
    checks.expect(held(alone) == ["false", "false"], "nothing is measured before the first call", held(alone))
    good, early = client.call("performance", action="findings", game=alone, wait_s=0)
    checks.expect(good and "No finding stands." in early and "The diagnosis began" in early and "main thread" in early
                  and "These rules need more time: " in early, "an empty list says what it cannot know yet", early)
    client.output(alone, "raised #")
    good, text = client.call("performance", action="findings", game=alone)
    number = re.search(r"^#(\d+) CPU-NODES-001 \(warning\)", text, re.MULTILINE)
    checks.expect(good and number is not None and "1 finding stands" in text, "a finding is listed", text)
    checks.expect("need a figure" not in text and "GPU-" in text, "and the rules that cannot answer without a window", text)
    good, text = client.call("performance", action="prompt", game=alone, finding="CPU-NODES-001")
    checks.expect(good and "which stands. Rule CPU-NODES-001, version " in text, "a rule names its standing finding", text[:300])
    client.output(alone, "cycles done")
    good, text = client.call("performance", action="findings", game=alone)
    ended = re.findall(r"^#(\d+) CPU-NODES-001 .*, ended \d+ s ago", text, re.MULTILINE)
    checks.expect(good and "No finding stands, 2 ended." in text and len(ended) == 2, "ended findings of one rule stay apart", text)
    good, refused = client.call("performance", action="prompt", game=alone, finding="CPU-NODES-001")
    checks.expect(not good and refused.startswith("bad_value") and all(f"#{one}" in refused for one in ended), "a rule with several needs a number", refused)
    for one in ended:
        good, text = client.call("performance", action="prompt", game=alone, finding=one)
        body = text.split("\n", 1)[-1]
        button, script = told_text(client, alone, "BUTTON", one), told_text(client, alone, "SCRIPT", one)
        checks.expect(good and body == button == script, "the link, the button and the script give the same text", (body, button, script))
        good, page = client.call("performance", action="prompt", game=alone, finding=one, max_chars=3000)
        pages = [page.split("\n", 1)[1]]
        while found := re.search(r"next=(\S+)", page.split("\n", 1)[0]):
            page = client.call("performance", action="prompt", cursor=found.group(1), max_chars=3000)[1]
            pages.append(page.split("\n", 1)[1])
        checks.expect(len(pages) > 1 and "\n".join(pages).rstrip() == button.rstrip(), "its pages join to that text", pages)
    good, form = client.call("performance", action="verdict", game=alone, finding=ended[0])
    checks.expect(good and "Nothing was sent." in form and "- Rule: CPU-NODES-001, version " in form and re.search(r"^- Finding: It ended after \d+ s\. (The rule's own check|No check of a cure was completed)", form, re.MULTILINE) is not None
                  and re.search(r"^\| `nodes_processing` \| [\d,]+ \| \|$", form, re.MULTILINE) is not None, "the form for a verdict has what the game knows", form)
    checks.expect("res://" not in form and "/root" not in form and "belong to your project" not in form, "and it names nothing of the project", form)
    good, refused = client.call("performance", action="rewrite", game=alone, finding=ended[0])
    checks.expect(not good and refused.startswith("not_found"), "without advice there is no rewrite text", refused)
    good, refused = client.call("performance", action="prompt", game=alone, finding="NO-SUCH-RULE")
    checks.expect(not good and refused.startswith("not_found"), "a wrong name is refused", refused)
    good, text = client.call("performance", action="findings", game=alone, run_s=0)
    checks.expect(good and "The diagnosis ran for" in text and held(alone) == ["false", "false"], "run_s 0 stops it", text)
    good, text = client.call("performance", action="findings", game=alone, run_s=1, wait_s=3)
    checks.expect(good and "The diagnosis ran for" in text and held(alone) == ["false", "false"], "and its time ends by itself", text)
    client.call("session", action="stop", game=alone)

    # The view that hid held the diagnosis before the link did, or not. Neither end may stop the other.
    checks.expect(held(first) == ["true", "true"] and held(later) == ["false", "false"], "a view holds the diagnosis while it is open", (held(first), held(later)))
    good, text = client.call("performance", action="findings", game=first)
    checks.expect(good and "1 finding stands" in text and "or later, because the game also uses it" in text, "the link joins the diagnosis of an open view", text)
    good, text = client.call("performance", action="findings", game=first, run_s=0)
    checks.expect(good and "1 finding stands" in text and "it goes on, because the game also uses it" in text and "stopped" not in text,
                  "after the time of the link, the list says that the diagnosis goes on", text)
    checks.expect(held(first) == ["true", "true"], "and leaves it to the view", held(first))
    client.call("session", action="stop", game=first)
    client.call("session", action="stop", game=later)

    slow_script = client.output(slow, "BUTTON #") and client.call("performance", action="findings", game=slow)[1]
    number = re.search(r"^#(\d+) CPU-SCRIPT-001 .* Rewrite advice: ready\.", slow_script, re.MULTILINE)
    checks.expect(number is not None, "the list says that the rewrite advice is ready", slow_script)
    if number is not None:
        good, text = client.call("performance", action="rewrite", game=slow, finding=number.group(1))
        body = text.split("\n", 1)[-1]
        button, script = told_text(client, slow, "BUTTON", number.group(1)), told_text(client, slow, "SCRIPT", number.group(1))
        # The diagnosis keeps the cost of a standing finding up to date, so only this number may differ.
        body, button, script = (re.sub(r"(Cost of the finding: )[\d.]+", r"\1…", one) for one in (body, button, script))
        checks.expect(good and "units.nearest" in body and body == button == script, "the link, the button and the script give the same rewrite text", (text, button, script))
        client.call("performance", action="findings", game=slow, run_s=0)
        good, refused = client.call("performance", action="rewrite", game=slow, finding=number.group(1))
        checks.expect(not good and "Use the action `findings` again" in refused, "after its time, the refusal says how to get the advice", refused)
        client.call("performance", action="findings", game=slow, wait_s=0)
        good, text = client.call("performance", action="rewrite", game=slow, finding=number.group(1))
        checks.expect(good and "units.nearest" in text, "and the advice is there again", text)
    client.call("session", action="stop", game=slow)

    game = start("--cycles=0", "--view-hides=3")
    client.call("performance", action="findings", game=game, wait_s=5)
    checks.expect(held(game) == ["true", "false"], "a view that hides leaves the diagnosis to the link", held(game))
    client.call("session", action="stop", game=game)


def performance_of_new_game(client: Client, *actions: str) -> list[tuple[bool, str]]:
    """What `performance` answers to each of the actions in a game of its own."""
    client.start()
    answers = [client.call("performance", action=action, **({} if action == "findings" else {"finding": "1"})) for action in actions]
    client.stop()
    return answers


def check_modules_off(checks: Checks, options: argparse.Namespace) -> None:
    """With a module off, `performance` says which one and which setting, and the rest of the link works."""
    with tempfile.TemporaryDirectory(prefix="pitwall-modules-") as folder:
        copy = argparse.Namespace(**vars(options))
        copy.project = Path(folder) / "project"
        shutil.copytree(options.project, copy.project)
        for module in ("diagnose", "guide", "advisor"):
            (copy.project / "override.cfg").write_text(f"[gubbins]\n\nmodules/{module}/enabled=false\n", encoding="utf-8")
            named = f"The module `{module}` is off in this project: the Project Setting gubbins/modules/{module}/enabled is false."
            with Client(copy) as client:
                findings, rewrite = performance_of_new_game(client, "findings", "rewrite")
            checks.expect(named in findings[1] and findings[0] == (module == "advisor"), f"without {module}, the list says what is off", findings)
            checks.expect(named in rewrite[1] and not rewrite[0], f"and so does the refusal of the rewrite text without {module}", rewrite)


def check_not_built(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    """The library was built without the modules guide and advisor."""
    for good, text in performance_of_new_game(client, "findings", "prompt", "rewrite"):
        checks.expect(not good and text.startswith("not_found") and "was built without the module `guide`" in text,
                      "`performance` names the module that the library lacks", text)


def check_held(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    """A start with `paused` holds the game before its first physics step and its first frame."""

    def start(*arguments: str) -> tuple[str, list[str]]:
        text = client.call("session", action="start", scene=COMPARE_SCENE, headless=True, paused=True, args=list(arguments))[1]
        return text, ran()

    def ran() -> list[str]:
        text = client.call("inspect", view="node", path="CompareGame", properties=["tick", "frames"])[1]
        return re.findall(r"^\s*(tick|frames)\b\D*(\d+)", text, re.MULTILINE)

    for arguments, what in (((), "a game starts held"), (("--own-pause",), "and one that pauses itself"), (("--ends-pause",), "and one that ends a pause as it gets ready")):
        text, seen = start(*arguments)
        checks.expect(": paused by an agent. " in text and "PAUSED" not in text and "Not paused" not in text, what, text)
        checks.expect(seen == [("tick", "0"), ("frames", "0")], "no node of it processed", seen)
        client.call("session", action="step", frames=5)
        checks.expect(ran()[:1] == [("tick", "5")], "and its steps run from there", ran())
        client.stop()
    text = client.call("session", action="start", scene=COMPARE_SCENE, headless=True, seed=7)[1]
    checks.expect("Seed 7 for `randi`" in text and "Still random: a RandomNumberGenerator without a seed" in text and ": running" in text, "a start says what its seed does not fix", text)
    client.stop()
    text, seen = start("--no-pause")
    checks.expect("NOT PAUSED: the game ended the pause itself" in text and ": running" in text, "a game that ends the pause is told", text)
    status = client.call("session", action="status")[1]
    checks.expect(": running" in status, "and runs", status)
    client.stop()


def check_fixed(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    """A start with `fixed_time`: one frame for each physics step, not in real time, and a rest while the game is held."""
    fixed = "Fixed time: one frame for each physics step, 60 a second of the game. A second of the game is not a real second."
    counts = [watched(name, "CompareGame") for name in ("tick", "frames", "way")]

    def start(*arguments: str, **more: object) -> tuple[str, str]:
        text = client.call("session", action="start", scene=COMPARE_SCENE, headless=True, fixed_time=True, args=list(arguments), **more)[1]
        return text.split(":", 1)[0], text

    def frame_of(game: str) -> int:
        """The physics frame of a held game. Each frame has one, and the count goes on while the nodes stand still."""
        return int(re.search(r"physics frame (\d+)\.", client.call("input", game=game, do=[{"wait": 1}])[1]).group(1))

    games = []
    for _count in range(2):
        game, text = start(paused=True, seed=7)
        checks.expect(": paused by an agent" in text and fixed in text, "a start says that its seconds are not real", text)
        checks.expect("Seed 7 for `randi`" in text and "`randomize()`, and threads." in text, "with fixed time, the seed says nothing of real time", text)
        client.call("watch", action="start", game=game, values=counts, steps=600)
        began = time.monotonic()
        client.call("session", action="step", game=game, frames=600)
        checks.expect(time.monotonic() - began < 10, "ten seconds of the game take less than that", time.monotonic() - began)
        games.append(game)
    text = client.call("watch", action="compare", game=games[0], **{"with": games[1]})[1]
    checks.expect("exactly the same in all 600 steps" in text, "two runs count the same frames in each step", text)
    text = client.call("inspect", game=games[0], view="node", path="CompareGame", properties=["tick", "frames"])[1]
    checks.expect(re.findall(r"^\s*(?:tick|frames)\b\D*(\d+)", text, re.MULTILINE) == ["600", "600"], "each step is one frame", text)
    client.call("session", action="stop", game=games[1])

    before, began = frame_of(games[0]), time.monotonic()
    time.sleep(2)
    a_second = (frame_of(games[0]) - before) / (time.monotonic() - began)
    checks.expect(0 < a_second < 1000, "a held game rests, and goes on with its frames", a_second)
    text = client.call("session", action="resume", game=games[0])[1]
    checks.expect(": running" in text and "it now runs as fast as it can, and not in real time" in text, "resume says that the game does not keep to real time", text)
    text = client.call("session", action="status", game=games[0], wait_s=2)[1]
    ran = re.search(r"\n  (\d+) physics steps ran in the (\d+\.\d) real seconds of this wait\.", text)
    checks.expect(fixed in text and ran is not None and int(ran.group(1)) > 240 and float(ran.group(2)) >= 2, "a wait is in real seconds, and tells the steps in them", text)
    client.stop()

    _game, text = start("--120", paused=True)
    checks.expect("Fixed time: 60 frames and 120 physics steps a second of the game." in text, "a game that changes its physics steps is told", text)
    client.stop()
    text = client.call("session", action="start", scene=COMPARE_SCENE, headless=True)[1]
    checks.expect("Fixed time" not in text, "a game in real time says nothing of it", text)
    client.stop()


def on_hidden_desktop(options: argparse.Namespace, part: str) -> tuple[int | None, str]:
    """Runs a part as a whole on a desktop that nobody sees. Gives its exit code and its output."""
    import hidden_desktop
    return hidden_desktop.run([sys.executable, str(Path(__file__).resolve()), "--godot", options.godot, "--pitwall", str(Path(options.pitwall).resolve()),
                               "--project", str(options.project), "--part", part], 2 * HUNG_S)


def check_alert(checks: Checks, options: argparse.Namespace) -> None:
    """`OS.alert` holds the main thread, and its window opens on the screen."""
    code, output = on_hidden_desktop(options, "alert-on-this-desktop")
    checks.expect(code == 0, "a message window of the system is told", output)


def check_alert_here(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    text = status_of(client, "--alert", waits=True)
    checks.expect(": not_answering, process frame " in text and '\n  Open message window of the system: "Save failed" with the text "The disk is full."' in text,
                  "status names the message window", text)
    client.stop()


def status_of(client: Client, *arguments: str, **more: object) -> str:
    """Starts the silent game, lets it run for a count of its frames, and gives what `status` says of it."""
    good, text = client.call("session", action="start", scene=SILENT_SCENE, headless=True, args=list(arguments))
    if not good:
        raise SystemExit("The silent game did not start:\n" + text)
    client.output(text.split(":", 1)[0], "process ")
    time.sleep(SILENT_S)
    return client.call("session", action="status", **more)[1]


def wait_lines(text: str) -> list[str]:
    return [re.sub(r"\d+\.\d s", "N s", line.strip()) for line in text.split("\n  Which function waits")[0].splitlines() if line.startswith("    ")]


def check_silent(checks: Checks, client: Client, options: argparse.Namespace) -> None:
    text = status_of(client)
    frames = re.search(r"\b(\d+) frames? in the last second", text)
    time.sleep(LONG_SILENCE_S - SILENT_S)
    _, later = client.call("session", action="status")
    age = re.search(r"last log line came (\d+) s ago", later)
    # A busy machine gives fewer frames, and never more than the game allows.
    checks.expect(frames is not None and 1 <= int(frames.group(1)) <= MOST_SILENT_FRAMES, "a healthy game says how many frames came", text)
    checks.expect(age is not None and LONG_SILENCE_S <= int(age.group(1)) <= LONG_SILENCE_S + HUNG_S, "and after a long silence how old its last log line is", later)
    checks.expect("\n  " not in text, "and nothing of windows or waits", text)
    good, text = client.call("session", action="status", waits=True)
    checks.expect("Open waits: 0 `await`" in text and "Not seen: create_timer" in text, "a game without a wait says what is not seen", text)
    client.stop()

    text = status_of(client, "--slow")
    frames = re.search(r"\b(\d+) frames? in the last second", text)
    checks.expect(frames is not None and 1 <= int(frames.group(1)) <= 6, "a slow game has few frames", text)
    client.stop()
    text = status_of(client, "--very-slow")
    checks.expect(re.search(r"\. [12] frames? in the engine's last count, which took more than a second because of a frame of at least \d+ s\.", text) is not None, "a frame of more than a second is told", text)
    client.stop()

    text = status_of(client, "--waits", waits=True)
    lines = wait_lines(text)
    checks.expect("Open waits: 9 `await` on signals" in text and [line for line in lines if line not in FRAME_WAITS] == WAITS,
                  "each wait on a node, a tween or the tree is told once", text)
    checks.expect("Which function waits: not known" in text, "and that nobody knows which function waits", text)
    good, text = client.call("logs", kinds=["output"], match="a wait tells ")
    # A later engine may tell the function. Then `waits` can name it, and its text is no longer true.
    checks.expect("a wait tells _signal_callback, GDScriptFunctionState, completed" in text.splitlines()[-1], "this engine does not tell it", text)
    good, text = client.call("session", action="status", waits=True)
    lines = wait_lines(text)
    checks.expect(FRAME_WAITS <= set(lines) and len(lines) == len(WAITS) + len(FRAME_WAITS), "a wait for the next frame is told too", text)
    client.call("session", action="pause")
    good, text = client.call("session", action="status", waits=True)
    checks.expect(good and "/root/SilentGame/Running: timeout, " in text and text.count("the timer is paused") == 2, "a pause holds the timers", text)
    client.stop()
    text = status_of(client, "--waits", "--crowd", waits=True)
    checks.expect(re.search(r"Open waits: 9 `await` on signals of nodes, tweens and the SceneTree, read over \d+ frames\.", text) is not None, "and in a tree of 10,000 nodes too", text)
    client.stop()
    text = status_of(client, "--many", waits=True)
    checks.expect("Open waits: 25 `await`" in text and "the first 20 of 25 signals" in text and "Bell0:" in text and "Bell19:" in text and "Bell20:" not in text,
                  "a long list keeps the first ones and the whole count", text)
    client.stop()

    text = status_of(client, "--loop", waits=True)
    line = 1 + next(index for index, code in enumerate((options.project / "tests/remote/silent_game.gd").read_text(encoding="utf-8").splitlines()) if "await SilentFrames.next(" in code)
    checks.expect(f"\n    res://tests/remote/silent_game.gd: line {line} while (next)\n" in text, "a loop that calls a function which waits for the next frame is told", text)
    checks.expect("\n    res://tests/remote/silent_frames.gd: line 9 for\n" in text and "2 places in 2 loaded scripts" in text, "and the loop of that function, and no other", text)
    unused = (options.project / "tests/remote/silent_unused.gd").read_text(encoding="utf-8")
    good, text = client.call("logs", kinds=["output"], match="silent_unused.gd")
    checks.expect("No lines" in text and "\t\tawait get_tree().process_frame\n" in unused and '\tprint("silent_unused.gd was loaded")\n' in unused, "the search loads no script", text)
    client.stop()

    text = status_of(client, "--windows")
    checks.expect('\n  Open window of the game: AcceptDialog "Save failed" with the text "The disk\\nis full.", takes all input, /root/SilentGame/SaveFailed.' in text,
                  "a message window is told", text)
    checks.expect('\n  Open window of the game: Window "Tools", /root/SilentGame/Tools.' in text and text.count("Open window") == 2,
                  "another window too, but no menu, no tooltip and no hidden one", text)
    client.stop()


def start_input_game(client: Client, *arguments: str, headless: bool = True, scene: str = INPUT_SCENE) -> tuple[str, str]:
    """Starts and pauses the game that counts its inputs. Gives its id and the answer of the start."""
    good, text = client.call("session", action="start", scene=scene, headless=headless, args=list(arguments))
    if not good:
        raise SystemExit("The game for the inputs did not start:\n" + text)
    client.call("session", action="pause")
    return text.split(":", 1)[0], text


def counts(client: Client, *names: str) -> dict[str, str]:
    """Variables of the game that counts its inputs."""
    text = client.call("inspect", view="node", path="/root/InputGame", properties=list(names))[1]
    return dict(re.findall(r"^\s*(\w+) = (.*)$", text, re.MULTILINE))


def wait_for_walk(client: Client, before: int) -> None:
    """Waits until an input of another call walks."""
    deadline = time.monotonic() + HUNG_S
    while int(counts(client, "walked")["walked"]) < before + 5:
        if time.monotonic() > deadline:
            raise SystemExit("The game got no input that makes it walk.")
        time.sleep(0.02)


def expect_input(checks: Checks, client: Client, what: str, wanted: dict[str, object], *entries: dict[str, object], said: tuple[str, ...] = (), good: bool = True) -> str:
    """Sends `entries`, and expects by how much the game's numbers change, or their new value where it is a text."""
    numbers = {name: value for name, value in wanted.items() if isinstance(value, int)}
    before = counts(client, *wanted)
    went, text = client.call("input", do=list(entries))
    after = counts(client, *wanted, "is_anything_down")
    change = {name: int(after[name]) - int(before[name]) if name in numbers else after[name] for name in wanted}
    checks.expect(went == good and change == wanted and all(part in text for part in said), what, (change, text))
    checks.expect(not good or ("paused by an agent" in text and after["is_anything_down"] == "false"), what + ", then all is up and the game is paused", (after, text))
    return text


def cut_drag(checks: Checks, client: Client, what: str, slot: str, item: str, free: str, entries: list[dict[str, object]]) -> None:
    """Pauses the game in a drag, as soon as its item is over the slot `free`, and expects it back in `slot`."""
    before = counts(client, "drops", "drag_ends", "drag_begins")
    dragged = client.begin("input", do=entries)
    deadline = time.monotonic() + 8
    # Both in one call: the name is from the drag before until this one begins.
    while (now := counts(client, "asked", "drag_begins"))["asked"] != f'"{free}"' or now["drag_begins"] == before["drag_begins"]:
        if time.monotonic() > deadline:
            break
        time.sleep(0.02)
    client.call("session", action="pause")
    text = client.end(dragged)[1]
    client.call("session", action="step", frames=2)
    after = counts(client, item, "asked", "drops", "drag_ends", "is_anything_down")
    checks.expect("sent, CUT after " in text and after == {item: f'"{slot}"', "asked": f'"{free}"', "drops": before["drops"], "drag_ends": str(int(before["drag_ends"]) + 1), "is_anything_down": "false"},
                  what + " gives its item back, once, and drops it nowhere", (before, now, after, text))


def check_input(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    game, started = start_input_game(client)
    checks.expect("\n  No window. View: 1152 x 648 pixels, the project's size." in started, "a game without a window has the view of the project", started)

    sent = functools.partial(expect_input, checks, client)
    sent("a text needs a field", {}, {"text": "Ada"}, said=("text of 3 characters: NOT SENT, no control has the focus.",))
    walk = {"press": "move_forward", "steps": 30}
    text = sent("an action is down for its steps", {"walked": 30, "walks": 1}, walk, said=("1 of 1 input sent, in ", "press move_forward: sent, down for 30 steps, as an action. Code that reads the key itself gets it only from `key` W or Up."))
    checks.expect("process frame" not in text, "a paused game tells no frame that goes on by itself", text)
    good, held = client.call("inspect", view="node", path="/root/InputGame", properties=["waiting", "went_on"])
    checks.expect(good and "<a function that waits for a signal, see `session` status with `waits`>" in held, "a function that waits is told in plain words", held)
    checks.expect("<a function that went on after its first wait, so it may have ended, see `session` status with `waits`>" in held, "and one that waits no more", held)
    sent("an action without a key does not take the note of the next one", {"walked": 1, "walks": 1}, {"press": "fire"}, {"press": "move_forward"},
         said=("press fire: sent, down for 1 step.", "gets it only from `key` W or Up."))
    # A slow machine may need some more, until a frame has seen the release.
    ran = [int(number) for number in re.search(r"in (\d+) physics steps, physics frames (\d+) to (\d+)\.", text).groups()]
    checks.expect(32 <= ran[0] <= 40 and ran[2] - ran[1] == ran[0] - 1, "the call names its physics frames", text)
    sent("a short press is seen once in each kind of frame", {"jumps": 1, "jumps_in_process": 1, "releases": 1}, {"press": "jump"})
    sent("a press that comes twice is two", {"jumps": 2, "jumps_in_process": 2, "releases": 2}, {"press": "jump"}, {"press": "jump"})
    text = sent("a wait takes its steps between two inputs", {"walked": 2, "walks": 2}, {"press": "move_forward"}, {"wait": 30}, {"press": "move_forward"},
                said=("2 of 2 inputs sent and 1 wait, in ", "\nwait 30: waited 30 steps.\n"))
    checks.expect(33 <= int(re.search(r"in (\d+) physics steps", text).group(1)) <= 42, "and the call counts them", text)
    text = sent("a call can only wait", {"walked": 0}, {"wait": 25}, said=("No input and 1 wait, in 25 physics steps", "wait 25: waited 25 steps.", "\nNothing new in the log."))
    sent("nothing waits after an input that could not be sent", {}, {"click": "Hidden"}, {"wait": 25}, said=("0 of 1 input sent", "wait 25: NOT BEGUN."), good=True)
    sent("entries go together", {"walked": 10, "jumps": 1}, {"press": "move_forward", "steps": 10}, {"press": "jump", "with": True})
    sent("a key reaches the action that has it", {"walked": 30}, {"key": "W", "steps": 30})
    sent("keys go together", {"saves": 1}, {"key": "Ctrl+S"})
    sent("a held key counts for a click", {"shift_clicks": 1, "clicks": 1}, {"key": "Shift", "steps": 4}, {"click": "Start", "with": True})
    sent("a click finds a control by its path", {"clicks": 1}, {"click": "/root/InputGame/Start"}, said=("click /root/InputGame/Start: sent, down for ", "at 70, 40, on Button \"Start\", /root/InputGame/Start."))
    sent("a click at a point names what it hits", {"clicks": 1}, {"click": [30, 30]}, said=("click 30, 30: sent", "on Button \"Start\", /root/InputGame/Start."))
    sent("a click beside every control reaches the world", {"world_clicks": 1}, {"click": [900, 500]}, said=("on no control, so the click goes on to the game's world.",))
    before = counts(client, "looked", "right_steps")
    good, text = client.call("input", do=[{"click": [900, 500], "button": "right", "steps": 20}, {"move": [40, -10], "steps": 20, "with": True}])
    after = counts(client, "looked", "right_steps")
    checks.expect(good and int(after["right_steps"]) - int(before["right_steps"]) == 20 and "A game without a window cannot capture the mouse." in text,
                  "a mouse button stays down, and a look says that the mouse is not captured", (before, after, text))
    way = [[float(part) for part in one["looked"].strip("()").split(",")] for one in (before, after)]
    good, _text = client.call("input", do=[{"move": [-40, 10], "steps": 7}])
    last = [float(part) for part in counts(client, "looked")["looked"].strip("()").split(",")]
    checks.expect(good and abs(last[0] - way[1][0] + 40) < 0.01 and abs(last[1] - way[1][1] - 10) < 0.01, "the way of the mouse is as long as asked", (way, last))
    sent("a click reaches a control in a SubViewport", {"inner_clicks": 1}, {"click": "Screen/View/Inner"}, said=("on Button \"Inner\"",))
    sent("a click opens a window of the game and reaches its button", {"dialog_clicks": 1}, {"click": "Open"}, {"click": "Dialog/Inside"}, said=("2 of 2 inputs sent",))
    sent("a click at a point names the control of an inner window", {"dialog_clicks": 1}, {"click": [370, 340]}, said=("on Button \"Inside\", /root/InputGame/Dialog/Inside.",))
    sent("a click at a point names the control of a SubViewport", {"inner_clicks": 1}, {"click": [340, 130]}, said=("on Button \"Inner\"",))
    sent("a control behind an inner window is not clicked", {"covered": 0}, {"click": "Behind"}, said=("click Behind: NOT SENT, at 480, 350 the mouse reaches the window \"\", /root/InputGame/Dialog.",))

    sent("a covered control is not clicked, and nothing follows", {"covered": 0, "jumps": 0}, {"click": "Covered"}, {"press": "jump"},
         said=("0 of 2 inputs sent", "click Covered: NOT SENT, at 190, 40 the mouse reaches Panel, /root/InputGame/Cover.", "press jump: NOT SENT."))
    sent("a control that is covered in part is clicked, and the answer tells what covers it", {}, {"click": "Half"},
         said=("at 610, 320, on Button, /root/InputGame/Half. But Panel, /root/InputGame/HalfCover, lies over a part of it, at 3 of 9 points.",))
    sent("the end of a drag is judged before the picture of what is dragged is there", {"potion_at": '"Bag"'}, {"click": "Bag", "to": "Half"},
                said=("on Button, /root/InputGame/Half. But Panel, /root/InputGame/HalfCover, lies over a part of it, at 3 of 9 points. What was dragged was NOT taken.",))
    sent("what is only cut off is not covered", {}, {"click": "List/Row"}, said=("on Button, /root/InputGame/List/Row.\n",))
    sent("a window of the game over a part of it counts", {}, {"click": "Beside"}, said=("on Button, /root/InputGame/Beside. But the window \"\", /root/InputGame/Dialog, lies over a part of it, at ",))
    text = sent("a long new log has its first lines, and the way to the rest", {}, {"click": "Chatty"}, said=("\nNew in the log:\n", "chatter 1\n", "There is more: `logs` with `after` "))
    last = [int(number) for number in re.findall(r"chatter (\d+)", text)][-1]
    rest = client.call("logs", kinds=["output"], after=int(re.search(r"with `after` (\d+)", text)[1]))[1]
    checks.expect(int(re.search(r"chatter (\d+)", rest)[1]) == last + 1, "the rest begins where the answer ended", (text, rest[:300]))
    sent("a name that is deeper in the tree is found", {}, {"click": "Inner"}, said=("Inner is at /root/InputGame/Screen/View/Inner",))
    text = client.call("inspect", view="node", path="Cover", properties=["mouse_filter", "size:x"])[1]
    checks.expect("\n  mouse_filter = 0 (Stop)\n  size:x = 100" in text, "a value of an enum has its name", text)
    sent("a button whose click mask leaves its middle out is not clicked there", {"rings": 0}, {"click": "Ring"}, said=("click Ring: NOT SENT, the mouse does not reach it at 932, 52.",))
    sent("and is clicked at its edge", {"rings": 1}, {"click": [905, 50]}, said=("on TextureButton, /root/InputGame/Ring.",))

    sent("a drag brings an item to a slot", {"potion_at": '"Belt"'}, {"click": "Bag", "to": "Belt"},
         said=("click Bag to Belt: sent, down for 11 steps, at 640, 100, on Panel, /root/InputGame/Bag. Let go at 800, 180, on Panel, /root/InputGame/Belt. What was dragged was taken.",))
    sent("a drag goes back from point to point", {"potion_at": '"Bag"'}, {"click": [800, 180], "to": [640, 100], "steps": 2}, said=("down for 3 steps",))
    sent("a drag that nobody takes is told", {"potion_at": '"Bag"'}, {"click": "Bag", "to": [900, 500]}, said=("on no control. What was dragged was NOT taken.",))
    sent("a drag from a button gives nothing", {"clicks": 0}, {"click": "Start", "to": "Belt"}, said=("No control gave anything to drag.",))
    sent("a drag to a covered control says what it hit", {"potion_at": '"Bag"'}, {"click": "Bag", "to": "Covered"}, said=("on Panel, /root/InputGame/Cover, and not on Covered. What was dragged was NOT taken.",))
    sent("a drag to a wrong name begins nothing", {"potion_at": '"Bag"'}, {"click": "Bag", "to": "Bolt"}, said=("NOT SENT, its end cannot be found: ",))
    sent("a drag to a hidden control picks up and stays", {"potion_at": '"Bag"'}, {"click": "Bag", "to": "Hidden"}, said=("at 640, 100, and no further, because it is not visible.",))

    sent("a finger presses a button", {"clicks": 1, "touches": 1, "lifts": 1}, {"click": "Start", "button": "touch"}, said=("touch Start: sent, down for 1 step, at 70, 40, on Button \"Start\", /root/InputGame/Start.",))
    sent("a finger is named what covers a control, and the game hears nothing", {"covered": 0, "touches": 0, "motions": 0}, {"click": "Covered", "button": "touch"},
         said=("touch Covered: NOT SENT, at 190, 40 the finger reaches Panel, /root/InputGame/Cover.",))
    sent("a finger reaches a control in a SubViewport", {"inner_clicks": 1}, {"click": "Screen/View/Inner", "button": "touch"}, said=("on Button \"Inner\"",))
    sent("a finger drags an item", {"potion_at": '"Belt"', "swiped": "(160.0, 80.0)", "touches": 1}, {"click": "Bag", "to": "Belt", "button": "touch"}, said=("touch Bag to Belt: sent, ", "What was dragged was taken.",))
    sent("the mouse goes on after a finger", {"potion_at": '"Bag"'}, {"click": "Belt", "to": "Bag"})
    sent("two fingers go together", {"swiped": "(120.0, 80.0)", "second_swiped": "(100.0, 0.0)", "touches": 2, "lifts": 1, "second_lifts": 1},
         {"click": [900, 500], "to": [860, 500], "button": "touch"}, {"click": [950, 500], "to": [1050, 500], "button": "touch2", "with": True}, said=("so the touch goes on to the game's world", "2 of 2 inputs sent"))

    sent("a finger reaches a control in the second view of a container", {"deep_clicks": 1}, {"click": "Twins/Second/Deep", "button": "touch"}, said=("on Button \"Deep\", /root/InputGame/Twins/Second/Deep.",))
    sent("and so does the mouse", {"deep_clicks": 1}, {"click": "Twins/Second/Deep"}, said=("on Button \"Deep\", /root/InputGame/Twins/Second/Deep.",))
    sent("a second finger presses a button, and is told to be no mouse", {"clicks": 1}, {"click": [900, 500], "button": "touch", "steps": 5}, {"click": "Start", "button": "touch2", "with": True},
         said=("on Button \"Start\", /root/InputGame/Start. Another finger is down, and only the first one is a mouse too. A Button reacts to it, but a control that knows only the mouse does not.",))
    text = sent("a finger drags an item while a second one swipes", {"potion_at": '"Belt"'}, {"click": "Bag", "to": "Belt", "button": "touch", "steps": 20}, {"click": [950, 500], "to": [1050, 500], "button": "touch2", "steps": 15, "with": True},
         said=("on Panel, /root/InputGame/Belt. What was dragged was taken.", "Let go at 1050, 500, on no control."))
    checks.expect(text.count("dragged") == 1 and "anything to drag" not in text, "and the item is told of the first finger alone", text)
    sent("a finger brings it back", {"potion_at": '"Bag"'}, {"click": "Belt", "to": "Bag", "button": "touch"}, said=("on Panel, /root/InputGame/Bag. What was dragged was taken.",))
    sent("the mouse stays with the first finger", {"mouse_at": "(910.0, 500.0)"}, {"click": [900, 500], "button": "touch"}, {"click": [950, 500], "to": [1050, 500], "button": "touch2", "with": True}, {"move": [10, 0]})
    # The main view keeps the end of its own last drag, which must not be told of the next one.
    sent("a drag in the main view fails", {"potion_at": '"Bag"'}, {"click": "Bag", "to": [900, 500]}, said=("What was dragged was NOT taken.",))
    sent("a drag in a SubViewport tells that its item was taken", {"coin_at": '"Purse"'}, {"click": "Screen/View/Pocket", "to": "Screen/View/Purse"}, said=("on Panel, /root/InputGame/Screen/View/Purse. What was dragged was taken.",))
    sent("and back with a finger", {"coin_at": '"Pocket"'}, {"click": "Screen/View/Purse", "to": "Screen/View/Pocket", "button": "touch"}, said=("on Panel, /root/InputGame/Screen/View/Pocket. What was dragged was taken.",))

    found = "but the game finds no connected gamepad if it asks for one." if counts(client, "pads")["pads"] == "0" else "and a real gamepad is connected too"
    sent("a button of a gamepad reaches the action that has it", {"fires": 1, "fire_events": 1}, {"pad": "x"}, said=("pad X: sent, down for 1 step, " + found,))
    text = sent("a stick is pushed for its steps", {"walked": 20, "walks": 1, "stick_steps": 20}, {"pad": "left stick", "move": [0, -1], "steps": 20}, {"pad": "A"}, said=("pad left stick 0.0, -1.0: sent, down for 20 steps, " + found[:3], "pad A: sent, down for 1 step."))
    sent("a trigger is pressed by half", {"gas": "0.5"}, {"pad": "RT", "move": 0.5}, said=("pad RT 0.5: sent",))
    sent("and in full", {"gas": "1.0"}, {"pad": "RT"})
    sent("a disabled button is told", {}, {"click": "Off"}, said=("on Button \"Off\", /root/InputGame/Off. It is disabled.",))
    for path, reason in (("Hidden", "it is not visible"), ("Away", "is outside the view of 1152 x 648"), ("Nobody", "No node is at Nobody.")):
        sent(f"{path} is not clicked", {}, {"click": path}, said=(f"click {path}: NOT SENT, ", reason))
    for entry, reason in (({"press": "jmup"}, "The nearest are jump"), ({"key": "Nokey"}, "There is no key Nokey"), ({"press": "jump", "key": "W"}, "needs one of"), ({}, "needs one of"), ({"wait": 5, "steps": 5}, "Leave out `steps`"), ({"move": [1]}, "takes a way [x, y]"), ({"pad": "Z"}, "A gamepad has no Z. The names are A, B, "), ({"pad": "left stick"}, "A stick needs `move`"), ({"pad": "A", "move": 1}, "A is a button."),
                          ({"pad": "LT", "move": 2}, "a number from 0 to 1"), ({"key": "W", "to": "Belt"}, "goes with `click`"), ({"click": "Bag", "to": [1]}, "take the path of a node or a point"), ({"click": [1e39, 0]}, "take the path of a node or a point")):
        good, text = client.call("input", do=[{"press": "jump"}, entry])
        checks.expect(not good and text.startswith("bad_value") and reason in text and "Nothing was sent" in text, f"{entry} is refused before anything is sent", text)

    sent("a control that leaves the tree as the mouse comes is not clicked", {}, {"click": "Fleeting"}, said=("click Fleeting: NOT SENT, it left the game as the mouse came.",))
    good, text = client.call("input", do=[{"click": "Start"}, {"click": "Off", "with": True}])
    checks.expect(not good and "Two clicks with one button cannot begin together" in text, "one mouse button cannot click twice at once", text)
    good, text = client.call("input", do=[{"pad": "left stick", "move": [0, -1], "steps": 9}, {"pad": "left stick", "move": [1, 0], "with": True}])
    checks.expect(not good and "Two entries for one part of the gamepad cannot begin together" in text, "one stick is not pushed twice at once", text)
    for number in (0, 33):
        good, text = client.call("input", do=[{"press": "jump"}] * number)
        checks.expect(not good and text.startswith("bad_value") and "32" in text, f"a call with {number} entries is refused", text)
    good, text = client.call("input", do=[{"click": "Bag", "to": "Belt"}, {"move": [9, 9], "with": True}])
    checks.expect(not good and "only `touch2` can go together with it" in text, "nothing else moves the mouse in a drag", text)
    pairs = [{"press": "jump"}, {"key": "W", "steps": 600, "with": True}]
    good, text = client.call("input", do=pairs * 4)
    checks.expect(not good and "at most 1800 steps together, and these are 2400" in text, "the longest of the entries that go together counts for the limit", text)
    sent("Escape opens the menu, which pauses the game", {"walked": 0}, {"key": "Escape"}, {"press": "move_forward", "steps": 5})
    good, resumed = client.call("session", action="resume")
    checks.expect(good and "paused by the game itself" in resumed, "the game's own pause stays", resumed)
    client.call("session", action="pause")
    sent("a menu works in the game's own pause, and ends it", {"resumes": 1, "walked": 30}, {"click": "Menu/Resume"}, walk)
    good, resumed = client.call("session", action="resume")
    checks.expect(good and f"{game}: running" in resumed, "and then the game runs", resumed)
    moments = counts(client, "moment_a", "moment_b", "moment_c")
    checks.expect(len(moments) == 3 and len(set(moments.values())) == 1, "the values that a call names are of one frame", moments)
    good, text = client.call("inspect", view="node", path="/root/InputGame")
    checks.expect(good and re.search(r"Read in \d+ frames, so these values are not of one moment", text) is not None, "a node whose reading takes more frames says so", text[-400:])
    good, text = client.call("input", do=[{"press": "jump"}])
    checks.expect(not good and text.startswith("bad_value") and "not paused" in text, "an input needs a pause", text)

    client.call("session", action="pause")
    good, text = client.call("inspect", view="node", path="/root/InputGame")
    checks.expect(good and "Read in" not in text, "a node that the pause holds is read as of one moment", text[-400:])
    good, text = client.call("input", do=[{"click": "Entry"}, {"text": "Ada é"}])
    entry = client.call("inspect", view="node", path="Entry", properties=["text"])[1]
    checks.expect(good and 'text = "Ada é"' in entry and "into LineEdit, /root/InputGame/Entry" in text and "Ada" not in text, "a text goes into the field with the focus", (text, entry))
    good, text = client.call("input", do=[{"click": "Screen/View/Field"}, {"text": "Bo"}])
    entry = client.call("inspect", view="node", path="Screen/View/Field", properties=["text"])[1]
    checks.expect(good and 'text = "Bo"' in entry, "a text reaches a field in a SubViewport", (text, entry))
    for action, state in (("resume", "running"), ("pause", "paused by an agent")):
        client.call("session", action="pause")
        before = int(counts(client, "walked")["walked"])
        long_input = client.begin("input", do=[{"press": "move_forward", "steps": 600}, {"click": [900, 500], "button": "right", "steps": 600, "with": True}, {"press": "jump"}])
        wait_for_walk(client, before)
        good, refused = client.call("input", do=[{"press": "jump"}])
        checks.expect(not good and refused.startswith("busy"), "another input waits for the end of this one", refused)
        client.call("session", action=action)
        good, text = client.end(long_input)
        checks.expect(good and f"{game}: {state}" in text and "press move_forward: sent, CUT after " in text and "press jump: NOT SENT." in text, f"a {action} ends an input, which says so", text)
        client.call("session", action="pause")
        client.call("session", action="step", frames=2)
        checks.expect(counts(client, "is_anything_down")["is_anything_down"] == "false", f"and after the {action} nothing is down", text)

    # Over the free slot, where a mere release would drop it. A `click` with a `move` drags as a hand does.
    for what, slot, item, free, entries in (
            ("a drag that is cut", "Bag", "potion_at", "Belt", [{"click": "Bag", "to": "Belt", "steps": 240}]),
            ("a click with a movement that is cut", "Bag", "potion_at", "Belt", [{"click": "Bag", "steps": 300}, {"move": [160, 80], "steps": 60, "with": True}]),
            ("a finger's drag that is cut", "Bag", "potion_at", "Belt", [{"click": "Bag", "to": "Belt", "steps": 240, "button": "touch"}]),
            ("a cut drag in a SubViewport", "Pocket", "coin_at", "Purse", [{"click": "Screen/View/Pocket", "steps": 300}, {"move": [146, 0], "steps": 60, "with": True}])):
        cut_drag(checks, client, what, slot, item, free, entries)
    before = counts(client, "clicks", "touches", "lifts")
    deadline = time.monotonic() + 8
    touched = client.begin("input", do=[{"click": "Start", "button": "touch", "steps": 600}])
    while counts(client, "touches")["touches"] == before["touches"] and time.monotonic() < deadline:
        time.sleep(0.02)
    client.call("session", action="pause")
    text = client.end(touched)[1]
    client.call("session", action="step", frames=2)
    after = counts(client, "clicks", "touches", "lifts", "is_anything_down")
    checks.expect(after == {"clicks": before["clicks"], "touches": str(int(before["touches"]) + 1), "lifts": str(int(before["lifts"]) + 1), "is_anything_down": "false"}, "a finger that is taken away presses nothing", (before, after, text))

    cancelled = client.begin("input", do=[{"press": "move_forward", "steps": 600}])
    before = int(counts(client, "walked")["walked"])
    wait_for_walk(client, before)
    client.process.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/cancelled", "params": {"requestId": cancelled}}) + "\n")
    client.process.stdin.flush()
    deadline = time.monotonic() + 8
    while "paused by an agent" not in client.call("session", action="status")[1] and time.monotonic() < deadline:
        time.sleep(0.05)
    client.call("session", action="step", frames=2)
    checks.expect(time.monotonic() < deadline and counts(client, "is_anything_down")["is_anything_down"] == "false", "a call that is cancelled lets everything go up", counts(client, "walked"))

    good, text = client.call("input", do=[{"press": "jump"}, {"click": "Quit", "steps": 30}, {"press": "jump", "steps": 60}])
    checks.expect(good and re.match(rf"{game}: ended \d+ s ago, exit code 3\. It ended during the input\.", text) is not None and "press jump: sent, down for " in text and "click Quit: sent" in text,
                  "a game that quits during an input tells what was sent", text)
    game, started = start_input_game(client, "--size")
    checks.expect("View: 800 x 600 pixels, set by the game." in started, "a game that sets its own size keeps it", started)
    began = time.monotonic()
    good, text = client.call("input", do=[{"click": "Hang"}, {"press": "jump"}])
    checks.expect(good and "The game's main thread stopped during the input." in text and "click Hang: sent, down for " in text and "press jump: not sent yet." in text and time.monotonic() - began < 30,
                  "a game that hangs during an input tells what was sent", text)
    client.call("session", action="stop")

    game, started = start_input_game(client, "--stretch")
    checks.expect("View: 1920 x 1080 pixels, the project's size." in started, "a view that is stretched has its own size", started)
    sent("clicks find their control in it", {"clicks": 2}, {"click": "Start"}, {"click": [115, 55]}, said=("at 70, 40, on Button \"Start\"", "click 115, 55: sent"))
    client.stop()
    start_input_game(client, "--own-windows")
    sent("a click reaches a control where the game's windows are not drawn inside it", {"clicks": 1}, {"click": "Start"}, said=("on Button \"Start\"",))
    seen = counts(client, "embeds")
    checks.expect(seen == {"embeds": "false"}, "and the game keeps its own setting for them", seen)
    # From the button Start to Peek, which opens a window as the mouse comes.
    text = client.call("input", do=[{"move": [110, 120]}])[1]
    seen = counts(client, "embeds", "peeked")
    checks.expect(seen["embeds"] == "true" and seen["peeked"] != "0", "a window that opens during a movement keeps the setting for now", (seen, text))
    client.call("session", action="resume")
    deadline = time.monotonic() + HUNG_S
    while (seen := counts(client, "embeds", "peeked")) != {"embeds": "false", "peeked": "0"} and time.monotonic() < deadline:
        time.sleep(0.1)
    checks.expect(seen == {"embeds": "false", "peeked": "0"}, "and the game has it back as soon as that window closes", seen)
    client.call("session", action="pause")
    sent("a second click at one point does not pass an open window", {"clicks": 0}, {"click": "Open"}, {"wait": 5}, {"click": "Open"},
         said=("click Open: NOT SENT, another window of the game is open",))
    client.stop()
    start_input_game(client, "--own-windows", "--exclusive")
    sent("a finger does not pass a window that takes all input", {"touches": 0}, {"click": "Open"}, {"wait": 5}, {"click": "Start", "button": "touch"}, said=("touch Start: NOT SENT, another window of the game is open, which takes all input: the window \"\", /root/InputGame/Dialog. Close that window first.",))
    client.stop()
    start_input_game(client)
    crate = {"click": "Crate"}
    sent("an item of a control around a SubViewport is told to be taken", {"gem_at": '"Belt"'}, {**crate, "to": "Belt"}, said=("on Panel, /root/InputGame/Belt. What was dragged was taken.",))
    client.stop()
    start_input_game(client)
    # The main view keeps the end of its own last drag, which was taken.
    sent("a drag in the main view is taken", {"potion_at": '"Belt"'}, {"click": "Bag", "to": "Belt"}, said=("What was dragged was taken.",))
    sent("a drag in a SubViewport that nobody takes is told", {"coin_at": '"Pocket"'}, {"click": "Screen/View/Pocket", "to": [900, 500]}, said=("What was dragged was NOT taken.",))
    sent("a drag back frees the slot", {"potion_at": '"Bag"'}, {"click": "Belt", "to": "Bag"})
    sent("an item of a control around a SubViewport is told not to be taken", {"gem_at": '"Crate"'}, {**crate, "to": [900, 500]}, said=("What was dragged was NOT taken.",))
    cut_drag(checks, client, "a cut drag from a control around a SubViewport", "Crate", "gem_at", "Belt", [{**crate, "to": "Belt", "steps": 240}])
    cut_drag(checks, client, "a cut drag in a SubViewport whose container keeps the mouse from a slot around it", "Jar", "pearl_at", "Bowl", [{"click": "Shelf/Case/View/Jar", "steps": 300}, {"move": [146, 0], "steps": 60, "with": True}])
    client.stop()
    start_input_game(client, "--slow")
    sent("a slow game sees a press in _process once", {"jumps": 1, "jumps_in_process": 1, "held_in_process": 1, "releases": 1, "clicks": 1}, {"press": "jump"}, {"click": "Start"})
    before, after = counts(client, "looked"), client.call("input", do=[{"move": [30, 0]}]) and counts(client, "looked")
    way = [float(one["looked"].strip("()").split(",")[0]) for one in (before, after)]
    checks.expect(abs(way[1] - way[0] - 30) < 0.01, "in a slow game, the mouse moves no further than asked", way)
    client.stop()


def check_input_world(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    """Clicks on nodes of a game's world. The game tells which of its bodies the engine picked for the last press."""
    start_input_game(client, scene=INPUT_WORLD_SCENE)
    sent = functools.partial(expect_input, checks, client)

    def hits(what: str, path: str, picked: str, *said: str) -> None:
        sent(what, {"picked": f'"{picked}"'}, {"click": path}, said=said)

    def misses(what: str, path: str, reason: str) -> None:
        sent(what, {"presses": 0}, {"click": path}, said=(f"click {path}: NOT SENT, {reason}",))

    hits("a click reaches a body in 3D", "Door/Body", "Door", ", on StaticBody3D, /root/InputGame/Door/Body.")
    hits("a click on a node reaches the body in it", "Door", "Door", ", on StaticBody3D, /root/InputGame/Door/Body.")
    hits("a click on a mesh reaches the body around it", "Door/Body/Mesh", "Door", ", on StaticBody3D, /root/InputGame/Door/Body.")
    hits("a click finds a ring whose middle is in the air", "Ring", "Ring", ", on StaticBody3D, /root/InputGame/Ring.")
    hits("a click finds the part of a body that is not behind another", "Half", "Half", ", on StaticBody3D, /root/InputGame/Half.")
    hits("a click finds the part of a body that no control covers", "Edge", "Edge", ", on Area2D, /root/InputGame/Edge.")
    hits("a body that the mouse does not pick is passed, and told", "Shop", "Shop", ". A ray for bodies alone meets StaticBody3D, /root/InputGame/Glass.")
    hits("a body behind an area is clicked for a ray, and the area is told", "Chest", "Zone", "Chest. But `_input_event` goes to Area3D, /root/InputGame/Zone, which is in front.")
    hits("a mesh without a body is clicked where it is drawn", "Bare", "", ", on MeshInstance3D, /root/InputGame/Bare. It has no collision shape there. A ray meets nothing.")
    hits("a node with nothing in it is clicked at its place, and what is there is told", "Mark", "Door", "Marker3D, /root/InputGame/Mark. It has no collision shape and draws nothing, so this is only its position. A ray meets StaticBody3D, /root/InputGame/Door/Body.")
    hits("so is one in 2D", "Mark2", "", "at 1100, 600, on Marker2D, /root/InputGame/Mark2. It has no collision shape and draws nothing, so this is only its position. No body is at that point.")
    hits("a body with no layer is clicked, and told", "Lost", "", ". No ray finds its collision shape. Look at its collision_layer. A ray meets nothing.")
    hits("a control that passes the mouse on stops no click", "Seen", "Seen", ", on Area2D, /root/InputGame/Seen.")
    hits("all that is at one point in 2D is told", "Coin", "Coin", ", on Area2D, /root/InputGame/Coin. At the same point: StaticBody2D, /root/InputGame/Crate.")
    hits("a body in 2D that is not pickable is told", "Crate", "Coin", ", on StaticBody2D, /root/InputGame/Crate. Its input_pickable is off, so its `_input_event` gets nothing.")
    hits("a click reaches a body of a canvas layer", "Layer/Gem", "Gem", ", on Area2D, /root/InputGame/Layer/Gem.")
    hits("a drawing in 2D without a body is clicked in its middle", "Flat", "", "at 930, 330, on Polygon2D, /root/InputGame/Flat. It has no collision shape there.")
    hits("a picture in 2D without a body is clicked in its middle", "Picture", "", "at 1040, 340, on Sprite2D, /root/InputGame/Picture. It has no collision shape there.")
    hits("a click reaches a body in a SubViewport", "Screen/View/Inside", "Inside", ", on StaticBody3D, /root/InputGame/Screen/View/Inside.")
    sent("a drag goes from a body to another in 3D", {"picked": '"Door"', "dropped": '"Ring"'}, {"click": "Door", "to": "Ring"},
         said=("on StaticBody3D, /root/InputGame/Door/Body. Let go at ", ", on StaticBody3D, /root/InputGame/Ring. No control gave anything to drag."))
    sent("a drag goes from a body to another in 2D", {"picked": '"Coin"', "dropped": '"Gem"'}, {"click": "Coin", "to": "Layer/Gem", "steps": 5}, said=("down for 6 steps",))
    sent("a drag tells what is in front of its end", {"dropped": '"Wall"'}, {"click": "Door", "to": "Hid"}, said=("But StaticBody3D, /root/InputGame/Wall is in front of it.",))
    misses("a body behind another is not clicked", "Hid", "StaticBody3D, /root/InputGame/Wall is in front of it.")
    misses("a body behind the camera is not clicked", "Back", "it is behind the camera.")
    misses("a body beyond the camera's sight is not clicked", "Far", "it is farther away than the camera sees.")
    misses("a body beside the view is not clicked", "Side", "it is outside the view of the camera, at ")
    misses("a hidden node is not clicked", "Gone", "it is not visible.")
    misses("a node without a place is not clicked", "Timer", "it is Timer, /root/InputGame/Timer, which has no place in the view.")
    misses("a body in a view whose container ignores the mouse is not clicked", "Deaf/View/Unheard", "the mouse filter of its SubViewportContainer is Ignore")
    misses("a body in a view that takes no input is not clicked", "Shut/View/Unseen", "gui_disable_input is on in its view, /root/InputGame/Shut/View.")
    text = client.call("input", do=[{"click": "Long"}])[1]
    checks.expect("NOT SENT, it is outside the view of the camera, at " in text and "A part of it may be at " in text and "but there is Panel, /root/InputGame/Blind." in text, "what covers the end of a long body is told", text)
    sent("a pile of bodies in 2D is told to its last one", {"presses": 1}, {"click": "Pile0"}, said=("At the same point: ", "; and 1 more."))
    misses("a body under a control is not clicked", "Under", "at 700, 560 the mouse reaches Panel, /root/InputGame/Cover.")
    client.call("session", action="stop")
    start_input_game(client, "--no-mouse", scene=INPUT_WORLD_SCENE)
    touch = {"click": "Door", "button": "touch"}
    sent("a finger reaches a body in a game where it is no mouse", {"picked": '"Door"'}, touch, said=("touch Door: sent, down for 1 step, at ", ", on StaticBody3D, /root/InputGame/Door/Body."))
    sent("a finger moves from a body to another", {"picked": '"Door"', "dropped": '"Ring"'}, {**touch, "to": "Ring"})
    sent("a finger that is no mouse presses a button, and the answer says what does not react", {"presses": 1, "knocks": 1}, {"click": "Knob", "button": "touch"}, said=("on Button, /root/InputGame/Knob. The project has emulate_mouse_from_touch off. A Button reacts to it, but a control that knows only the mouse does not.",))
    client.call("session", action="stop")
    start_input_game(client, "--turn", scene=INPUT_WORLD_SCENE)
    sent("a drag finds its end while the camera turns", {"picked": '"Door"', "dropped": '"Ring"'}, {"click": "Door", "to": "Ring", "steps": 15}, said=("on StaticBody3D, /root/InputGame/Ring.",))
    client.call("session", action="stop")


def check_input_of_two(checks: Checks, options: argparse.Namespace) -> None:
    """The server that sent an input is ended by force, and the game belongs to another one."""
    with Client(options) as owner:
        start_input_game(owner)
        other = Client(options, "--allow-hold")
        before = int(counts(owner, "walked")["walked"])
        other.begin("input", do=[{"press": "move_forward", "steps": 240}, {"key": "Shift", "steps": 240, "with": True}])
        wait_for_walk(owner, before)
        running = owner.call("session", action="status")[1]
        checks.expect(": running," in running, "the input is under way as its server is killed", running)
        other.process.kill()
        other.process.wait(HUNG_S)
        deadline = time.monotonic() + HUNG_S
        while "paused by an agent" not in owner.call("session", action="status")[1] and time.monotonic() < deadline:
            time.sleep(0.1)
        after = counts(owner, "walked", "is_anything_down")
        checks.expect(int(after["walked"]) == before + 240 and after["is_anything_down"] == "false", "an input whose server was killed ends, and everything goes up", (before, after))
        with Client(options) as stranger:
            good, text = stranger.call("input", do=[{"press": "jump"}])
            checks.expect(not good and text.startswith("not_allowed"), "a game of another server gets no input without the right for it", text)
        owner.stop()


def check_window_input(checks: Checks, options: argparse.Namespace) -> None:
    """A game with a window, whose other windows are windows of the system too."""
    code, output = on_hidden_desktop(options, "window-input-on-this-desktop")
    checks.expect(code == 0, "a game with a window gets its input", output)


def check_window_input_here(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    start_input_game(client, "--own-windows", headless=False)
    text = client.call("input", do=[{"click": "Start"}])[1]
    checks.expect(counts(client, "clicks")["clicks"] == "1", "a click reaches a control", text)
    # A press ends the wait for the tooltip, and a movement begins it again.
    text = client.call("input", do=[{"click": "Hint"}, {"move": [9, 0]}])[1]
    deadline = time.monotonic() + HUNG_S
    while counts(client, "windows")["windows"] != "2" and time.monotonic() < deadline:
        time.sleep(0.1)
        client.call("session", action="step", frames=2)
    checks.expect(counts(client, "windows", "hints") == {"windows": "2", "hints": "1"}, "a tooltip has a window of its own", text)
    text = client.call("input", do=[{"click": "Hint"}, {"click": "Start"}, {"click": "Hint"}])[1]
    checks.expect(counts(client, "clicks", "hints") == {"clicks": "2", "hints": "3"}, "a tooltip does not stop the next clicks", text)
    text = client.call("input", do=[{"click": "Bag", "to": "Belt"}])[1]
    checks.expect(counts(client, "potion_at")["potion_at"] == '"Belt"', "a drag brings an item to a slot", text)
    text = client.call("input", do=[{"click": "Belt", "to": "Bag", "button": "touch"}])[1]
    checks.expect(counts(client, "potion_at")["potion_at"] == '"Bag"', "a finger does too", text)
    text = client.call("input", do=[{"click": "Open"}, {"wait": 5}, {"click": "Start"}])[1]
    checks.expect(counts(client, "clicks")["clicks"] == "2" and "click Start: NOT SENT, another window of the game is open" in text, "an open window stops them, and the answer says so", text)
    client.stop()


def check_cost(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    """Prints what a physics step takes with a record and without one, in turns in one game. A figure, and no limit."""
    for count in COST_VALUES:
        client.call("session", action="start", scene=WATCH_SCENE, headless=True, args=["--busy"])
        values = [watched("position:x" if index % 2 else "position", f"WatchGame/Mover{index}", max=100) for index in range(count)]
        for _ in range(COST_TURNS):
            good, text = client.call("watch", action="start", values=values, steps=COST_STEPS)
            checks.expect(good, "a record runs beside a busy game", text)
            time.sleep(COST_STEPS / 60)
        seen = client.call("inspect", view="node", path="WatchGame", properties=["cost"])[1].splitlines()[-1].strip()
        print(f"{count} value(s), microseconds a step without | with a record: {seen}")
        client.stop()


def named(value: dict[str, object]) -> str:
    """The line of an answer that names a value."""
    least, most = value.get("min"), value.get("max")
    limits = "" if least is None and most is None else f", range at most {most}" if least is None else f", range at least {least}" if most is None else f", range {least} to {most}"
    return f"{value['path']} {value['property']}{limits}"


def check_launcher(checks: Checks, options: argparse.Namespace) -> None:
    """The program that starts the game goes on after it, as on a machine where it gets no processor time."""
    with tempfile.TemporaryDirectory(prefix="pitwall-launcher-") as folder:
        script = Path(folder) / "launcher.py"
        script.write_text(f"import subprocess, sys, time\nsubprocess.run(sys.argv[1:])\ntime.sleep({HUNG_S})\n", encoding="utf-8")
        with Client(options, "--launcher", f'"{sys.executable}" "{script}" "{options.godot}"') as client:
            game = client.start()
            # It is up, so it quits when it is asked.
            client.output(game, "tick ")
            good, stopped = client.stop()
            # On Linux, only the program that started a process can read its exit code.
            wanted = "ended, exit code 0" if sys.platform == "win32" else "ended. Its exit code is not known, because"
            checks.expect(good and wanted in stopped, "a late launcher does not hide the game's exit code", stopped)
            good, logs = client.call("logs", game=game)
            checks.expect(good and ("exit code 0" in logs.splitlines()[0]) == (sys.platform == "win32"), "also in the logs", logs)


def check_late(checks: Checks, options: argparse.Namespace) -> None:
    """A game whose link opens later than the call to start it may wait."""
    with tempfile.TemporaryDirectory(prefix="pitwall-late-") as folder:
        script = Path(folder) / "late.py"
        script.write_text(f"import subprocess, sys, time\nprint('late start', flush=True)\ntime.sleep({options.late_s})\nsys.exit(subprocess.run(sys.argv[1:]).returncode)\n",
                          encoding="utf-8")
        launcher = ("--launcher", f'"{sys.executable}" "{script}" "{options.godot}"')
        killed = Client(options, *launcher)
        good, text = killed.call("session", action="start", scene=SCENE, headless=True, wait_s=1)
        checks.expect(good and text.startswith("starting-") and "late start" in text, "a server that is killed has a game that starts", text)
        killed.process.kill()
        killed.process.wait(HUNG_S)
        with Client(options, *launcher) as client:
            good, text = client.call("session", action="start", scene=SCENE, headless=True, **({} if options.late_s > 50 else {"wait_s": 1}))
            name = text.split(":", 1)[0]
            checks.expect(good and name.startswith("starting-") and "has not opened its Pitwall link yet" in text and "late start" in text,
                          "a start that takes longer than its call goes on", text)
            good, text = client.call("session", action="status", game=name, wait_s=50)
            checks.expect(good and ": running, " in text and "first frame" not in text and re.search(r"Waited \d+ of 50 s\.", text) is not None and "Waited 50 " not in text,
                          "a wait of `status` ends when the game is ready", text)
            if sys.platform == "win32":
                listed = client.call("session", action="status")[1]
                checks.expect(listed.count(": running, ") == 1, "the game of the killed server never came", listed)
            good, text = client.call("logs", game=name, kinds=["output"], match="tick ", wait_s=50)
            checks.expect(good and "output: tick " in text, "the first name of the game stays good", text)
            good, stopped = client.call("session", action="stop", game=name, wait_s=50)
            wanted = "ended, exit code 0" if sys.platform == "win32" else ": ended"
            checks.expect(good and wanted in stopped, "and it ends as any other", stopped)
            deadline = time.monotonic() + HUNG_S
            while ": running, " in client.call("session", action="status")[1] and time.monotonic() < deadline:
                time.sleep(0.5)
            checks.expect(time.monotonic() < deadline, "no game of the killed server is left", client.call("session", action="status")[1])


def check_killed(checks: Checks, options: argparse.Namespace) -> None:
    client = Client(options)
    first = client.start()
    second = client.start("--hang")
    process_ids = [client.process_id(first), client.process_id(second)]
    client.output(second, "tick 120 ")
    checks.expect(all(runs(process_id) for process_id in process_ids), "two games run", process_ids)
    good, several = client.call("logs")
    checks.expect(not good and several.startswith("several_games") and first in several and second in several,
                  "nothing is guessed between two games", several)
    client.process.kill()
    client.process.wait(HUNG_S)
    checks.expect(ends(process_ids[0]), "a game ends with its server, though a later game had started", first)
    checks.expect(ends(process_ids[1]), "also one that hangs", second)
    with Client(options) as later:
        good, logs = later.call("logs", game=first, kinds=["output"], match="tick ")
        checks.expect(good and "output: tick " in logs, "a later server reads its log", logs)


def read_png(file: bytes) -> tuple[int, int, list[bytes]]:
    """The width, the height and the rows of a PNG file with three bytes for each pixel."""
    at, data, width, height = 8, b"", 0, 0
    while at < len(file):
        length, name = struct.unpack_from(">I4s", file, at)
        body = file[at + 8:at + 8 + length]
        at += length + 12
        if name == b"IHDR":
            width, height, depth, colours = struct.unpack_from(">IIBB", body)
            if (depth, colours) != (8, 2):
                raise SystemExit(f"The picture has the form {depth}, {colours}.")
        elif name == b"IDAT":
            data += body
    raw, step, rows = zlib.decompress(data), width * 3, []
    above = bytes(step)
    for y in range(height):
        kind, row = raw[y * (step + 1)], bytearray(raw[y * (step + 1) + 1:(y + 1) * (step + 1)])
        for x in range(step):
            left, up, corner = (row[x - 3], above[x], above[x - 3]) if x >= 3 else (0, above[x], 0)
            if kind == 4:
                guess = left + up - corner
                near = min((left, up, corner), key=lambda value: abs(guess - value))
            else:
                near = (0, left, up, (left + up) // 2)[kind]
            row[x] = (row[x] + near) & 0xFF
        above = bytes(row)
        rows.append(above)
    return width, height, rows


def colour_faults(file: bytes, first: tuple[int, int, int]) -> list[str]:
    """Where the picture is not in its four colours: five points of each part, near its edges too."""
    width, height, rows = read_png(file)
    faults = []
    for index, wanted in enumerate((first, *OTHER_COLOURS)):
        for across, down in ((0.25, 0.25), (0.02, 0.03), (0.48, 0.03), (0.02, 0.47), (0.48, 0.47)):
            x, y = int((across + index % 2 / 2) * width), int((down + index // 2 / 2) * height)
            seen = tuple(rows[y][x * 3:x * 3 + 3])
            if max(abs(one - other) for one, other in zip(seen, wanted)) > MOST_COLOUR_FAULT:
                faults.append(f"{seen} at {x}, {y} in place of {wanted}")
    return faults


def check_picture(checks: Checks, options: argparse.Namespace) -> None:
    cases = (("forward_plus", "safe", ()), ("forward_plus", "safe", ("--hdr", "--low-processor", "--still")),
             ("forward_plus", "separate", ()), ("forward_plus", "separate", ("--still",)),
             ("mobile", "safe", ()), ("mobile", "safe", ("--hdr", "--still")), ("gl_compatibility", "safe", ()),
             ("gl_compatibility", "safe", ("--hdr", "--low-processor", "--still")))
    with tempfile.TemporaryDirectory(prefix="pitwall-picture-") as folder:
        copy = argparse.Namespace(**vars(options))
        copy.project = Path(folder) / "project"
        shutil.copytree(options.project, copy.project)
        (copy.project / "override.cfg").write_text(
            "[display]\n\n"
            f"window/size/viewport_width={VIEW[0]}\nwindow/size/viewport_height={VIEW[1]}\n", encoding="utf-8")
        for method, thread, arguments in cases:
            case = " ".join((method, thread, *arguments))
            if options.case and case not in options.case:
                continue
            with Client(copy, "--allow-picture", "--launcher", drawn_launcher(options, method, thread)) as client:
                check_pictures_of(checks, client, case, options.keep)


def check_pictures_of(checks: Checks, client: Client, case: str, keep: Path | None) -> None:
    game = client.start("--colours", *case.split()[2:], headless=False)
    window = client.output(game, "window ")
    checks.expect("window mode 1, " in window and "no focus true" in window and "audio Dummy" in window,
                  f"{case}: the window is minimised, has no focus, and the game is silent", window)
    if "window mode 1, " not in window:
        client.stop()
        return
    client.output(game, "tick 30 ")
    client.call("session", action="pause")
    sizes = []
    shown = 0
    # Each side of the change: the second picture must not be the first one again.
    for wanted_side in (1024, 1024, 64, 2048):
        first = FIRST_COLOURS[client.last_tick(game) // COLOUR_TICKS % 2]
        began = time.monotonic()
        text, kind, file = client.picture(max_side=wanted_side)
        frame = re.search(r"as frame (\d+) was drawn", text)
        is_newer = frame is not None and int(frame[1]) > shown
        shown = int(frame[1]) if frame is not None else shown
        checks.expect(is_newer, f"{case}: a picture tells its frame, a new one each time", text)
        took = time.monotonic() - began
        if kind != "image/png":
            checks.expect(False, f"{case}: a picture comes", text or kind)
            break
        if keep is not None:
            (keep / f"{case.replace(' ', '_')}-{len(sizes)}.png").write_bytes(file)
        width, height, _ = read_png(file)
        sizes.append((width, height))
        faults = colour_faults(file, first)
        checks.expect(not faults, f"{case}: a picture of {wanted_side} has its colours", faults[:4])
        print(f"picture: {case}: {width} x {height}, {len(file)} bytes, {took * 1000:.0f} ms. {text.splitlines()[0]}")
        client.call("session", action="step", frames=COLOUR_TICKS)
    checks.expect(sizes == [(1024, 683), (1024, 683), (64, 43), VIEW], f"{case}: the pictures have their sizes", sizes)
    client.call("session", action="resume")
    text, kind, file = client.picture()
    checks.expect(kind == "image/png" and len(file) > 0, f"{case}: a game that runs gives a picture", text)
    client.output(game, "tick 340 ")
    drawn = {int(tick): int(count) for tick, count in re.findall(r"tick (\d+) drawn (\d+)", client.output(game, " drawn "))}
    # The pictures draw frames of their own, so no picture is taken between these ticks. A minimised window still draws.
    spans = {(1, 9): True, (15, 30): "--still" not in case, (240, 290): "--still" not in case, (310, 340): True}
    seen = {span: drawn.get(span[1], -1) > drawn.get(span[0], -1) for span in spans}
    checks.expect(seen == spans, f"{case}: the engine draws frames as before, and none while it is still", (seen, drawn.get(1), drawn.get(340)))
    # Before the stop: with a separate render thread, the engine prints an error of its own as it ends.
    good, logs = client.call("logs", game=game)
    checks.expect(good and re.findall(r"^#\d+ (.*error): ", logs, re.MULTILINE) == ["script error"],
                  f"{case}: a picture prints no error", logs)
    good, stopped = client.stop()
    checks.expect(good and "ended, exit code 0" in stopped, f"{case}: the game ends", stopped)


ONE_ENGINE = {"play": check_play, "inspect": check_inspect, "watch": check_watch, "compare": check_compare, "performance": check_performance, "figures": check_figures, "moment": check_moment, "person": check_person, "not-built": check_not_built, "held": check_held, "fixed": check_fixed, "silent": check_silent, "hang": check_hang, "crash": check_crash, "input": check_input, "input-world": check_input_world, "cost": check_cost, "alert-on-this-desktop": check_alert_here, "window-input-on-this-desktop": check_window_input_here}
OWN_CLIENTS = {"experiment": check_experiment, "experiment-drawn": check_experiment_drawn, "person-drawn": check_person_drawn, "modules-off": check_modules_off, "alert": check_alert, "window-input": check_window_input, "launcher": check_launcher, "late": check_late, "killed": check_killed, "input": check_input_of_two, "picture": check_picture}
ASKED_PARTS = ("cost", "not-built", "alert-on-this-desktop", "window-input-on-this-desktop")
DEFAULT_PARTS = (*(name for name in ONE_ENGINE if name not in ASKED_PARTS), "experiment", "modules-off", "alert", "window-input", "launcher", "late", "killed")
SKIPPED = {} if sys.platform == "win32" else dict.fromkeys(("alert", "window-input"), "its windows need a desktop that nobody sees, which only Windows has")
PARTS = (*DEFAULT_PARTS, *ASKED_PARTS, "picture", "experiment-drawn", "person-drawn")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--pitwall", required=True)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    parser.add_argument("--part", action="append", choices=PARTS, help="only this part (default: all but cost, not-built, picture, experiment-drawn, person-drawn and those on this desktop, which open a window)")
    parser.add_argument("--case", action="append", help='only this case of picture, such as "mobile safe --hdr", or of experiment-drawn, such as "load mobile", or of person-drawn, such as "hdr" (default: all)')
    parser.add_argument("--late-s", type=int, default=5, help="how long the launcher of the part `late` waits (default: 5). Over 50, the start waits its full time")
    parser.add_argument("--keep", type=Path, help="a folder for the pictures")
    add_card_option(parser)
    options = parser.parse_args(argv)
    parts = options.part or list(DEFAULT_PARTS)
    options.project = options.project.resolve()
    checks = Checks()
    for name in parts:
        if name in SKIPPED:
            print(f"{name}: SKIPPED on this system, because {SKIPPED[name]}.", flush=True)
    for name, part in ONE_ENGINE.items():
        if name in parts:
            # Each has a program of its own, because the limit of its games counts from the start of the program.
            with checks.part(name):
                with Client(options) as client:
                    part(checks, client, options)
                checks.expect(not client.strays, "the program writes nothing but messages", client.strays)
                checks.expect(client.process.returncode == 0, "the program ends with its input", client.process.returncode)
    with checks.part("server"):
        with Client(options, "--read-only") as client:
            good, refused = client.call("session", action="start")
            checks.expect(not good and refused.startswith("bad_value"), "a server that may only read starts nothing", refused)
    for name, part in OWN_CLIENTS.items():
        if name in parts and name not in SKIPPED:
            with checks.part(name + ", several servers" if name in ONE_ENGINE else name):
                part(checks, options)
    print(f"{checks.failed} check(s) failed." if checks.failed else f"All {checks.passed} checks passed.")
    return 1 if checks.failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
