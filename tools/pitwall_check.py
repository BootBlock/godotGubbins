#!/usr/bin/env python3
"""Check the pitwall program from outside: an agent's client starts it, and it starts, reads, pauses and stops real, headless
games (project/tests/remote/pitwall_game.tscn).

The regressions it catches: a game that is not found after its start, or whose error, stack or arguments do not arrive; a
step that lets another number of physics frames pass; a game that hangs and makes `status` or `logs` wait, or that cannot
be stopped; a call that may wait 50 s and gives up sooner, because the game is busy; a crash that is not in the logs; an
exit code that is lost, because the program that started the game ends late; a game that stays after its server was ended by force, also while a later
game of that server runs or its main thread hangs; and text on the program's output that is no message.

Usage: pitwall_check.py --godot <editor binary> --pitwall <program> [--project <folder>] [--part <name> ...]
The project is staged and imported. It exits with 0 when every check passed. The parts follow each other, because each
expects no other game of the project. Only `killed` runs two engines at a time.

The part `picture` needs a graphics card, so it runs only where --part names it. It starts drawn games, minimised and
without the focus, from a copy of the project, and takes a picture of four known colours on each renderer. The
regressions it catches: a picture that is empty, old, upside down or in wrong colours, or that never comes, because the
window is minimised, nothing changes, or another thread draws.
"""

from __future__ import annotations

import argparse
import base64
import json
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
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCENE = "res://tests/remote/pitwall_game.tscn"
MODERN = "2026-07-28"
# Longer than any answer takes, also on a busy machine: every wait ends as soon as what it waits for comes.
HUNG_S = 90.0
# How a refusal begins where the main thread did not begin the call in 2 s.
NOT_BEGUN = "not_answering: The game's main thread has not answered for "
# With the lifeline, these calls have every connection that a game takes.
MOST_WAITING = 3
STEP_FRAMES = 7
# The four parts of the drawn game's window. The first one changes at each COLOUR_TICKS physics frames.
FIRST_COLOURS = ((255, 0, 0), (255, 255, 0))
OTHER_COLOURS = ((0, 200, 40), (10, 30, 240), (128, 128, 128))
COLOUR_TICKS = 20
VIEW = (1200, 800)
# Rounding alone moves a value by one.
MOST_COLOUR_FAULT = 1


class Checks:
    def __init__(self) -> None:
        self.failed = 0
        self.passed = 0

    def expect(self, condition: bool, what: str, seen: object = "") -> None:
        if condition:
            self.passed += 1
        else:
            self.failed += 1
            print(f"FAIL: {what}. Seen: {seen}")


class Client:
    """The pitwall program, as an agent's client starts it. It ends with the `with` block."""

    def __init__(self, options: argparse.Namespace, *more: str) -> None:
        self.process = subprocess.Popen(
            [options.pitwall, "--project", str(options.project), "--godot", options.godot, *more],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8")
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
        content = self.answer(self.begin("inspect", view="screenshot", **arguments)).get("result", {}).get("content", [])
        text = "".join(part.get("text", "") for part in content)
        image = next((part for part in content if part["type"] == "image"), {})
        return text, image.get("mimeType", ""), base64.b64decode(image.get("data", ""))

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


def check_play(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    tools = [tool["name"] for tool in client.ask("tools/list")["result"]["tools"]]
    checks.expect(tools == ["session", "inspect", "logs", "guide"], "the program offers its tools", tools)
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
    waiting = [client.begin("logs", match="never printed", wait_s=50) for _ in range(MOST_WAITING)]
    checks.expect(client.is_full(game), "the calls that wait have every connection")
    good, stopped = client.stop()
    checks.expect(good and "ended, exit code 0" in stopped and not runs(process_id), "stop lets a busy game quit", stopped)
    ended = [client.end(number)[1] for number in waiting]
    checks.expect(all("It ended during this call." in text for text in ended), "and the calls that waited end", ended)
    good, logs = client.call("logs", game=game)
    checks.expect(good and f"{game}: ended" in logs and "script error" in logs and "_plant_script_error" in logs,
                  "the log of the ended game is there", logs)
    good, none = client.call("logs")
    checks.expect(not good and none.startswith("no_game") and game in none, "and is not guessed", none)


def check_hang(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    game = client.start("--hang")
    process_id = client.process_id(game)
    client.output(game, "tick 120 ")
    time.sleep(0.5)
    for tool, arguments, wanted in (("session", {"action": "status"}, "not_answering"), ("logs", {}, "script error")):
        good, text = client.call(tool, **arguments)
        # Only the game's own link knows that time, so the answer did not wait for the main thread.
        checks.expect(good and wanted in text and "not_answering, its main thread has not answered for " in text,
                      f"`{tool}` answers while the game hangs", text)
    good, stopped = client.call("session", action="stop")
    checks.expect(good and " s, and was ended by force" in stopped and not runs(process_id), "a game that hangs is ended", stopped)
    good, logs = client.call("logs", game=game)
    checks.expect(good and " by force" in logs.splitlines()[0] and "exit code" not in logs.splitlines()[0],
                  "and its log says how", logs)


def check_crash(checks: Checks, client: Client, _: argparse.Namespace) -> None:
    game = client.start("--crash")
    deadline = time.monotonic() + HUNG_S
    while f"{game}: ended" not in client.call("session", action="status")[1] and time.monotonic() < deadline:
        time.sleep(0.2)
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
            launcher = f'"{options.godot}" --xr-mode off --rendering-method {method} --render-thread {thread}'
            with Client(copy, "--allow-picture", "--launcher", launcher) as client:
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
    # Each side of the change: the second picture must not be the first one again.
    for wanted_side in (1024, 1024, 64, 2048):
        first = FIRST_COLOURS[client.last_tick(game) // COLOUR_TICKS % 2]
        began = time.monotonic()
        text, kind, file = client.picture(max_side=wanted_side)
        shown, now = (int(re.search(where, text)[1]) if re.search(where, text) else -1 for where in (r"as frame (\d+) was drawn", r", frame (\d+)"))
        checks.expect(0 < shown <= now, f"{case}: a picture tells its frame", text)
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


ONE_ENGINE = {"play": check_play, "inspect": check_inspect, "hang": check_hang, "crash": check_crash}
DEFAULT_PARTS = (*ONE_ENGINE, "launcher", "killed")
PARTS = (*DEFAULT_PARTS, "picture")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--pitwall", required=True)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    parser.add_argument("--part", action="append", choices=PARTS, help="only this part (default: all but picture)")
    parser.add_argument("--case", action="append", help='only this case of picture, such as "mobile safe --hdr" (default: all)')
    parser.add_argument("--keep", type=Path, help="a folder for the pictures")
    options = parser.parse_args(argv)
    parts = options.part or list(DEFAULT_PARTS)
    options.project = options.project.resolve()
    checks = Checks()
    with Client(options) as client:
        for name, part in ONE_ENGINE.items():
            if name in parts:
                part(checks, client, options)
    checks.expect(not client.strays, "the program writes nothing but messages", client.strays)
    checks.expect(client.process.returncode == 0, "the program ends with its input", client.process.returncode)
    with Client(options, "--read-only") as client:
        good, refused = client.call("session", action="start")
        checks.expect(not good and refused.startswith("bad_value"), "a server that may only read starts nothing", refused)
    if "launcher" in parts:
        check_launcher(checks, options)
    if "killed" in parts:
        check_killed(checks, options)
    if "picture" in parts:
        check_picture(checks, options)
    print(f"{checks.failed} check(s) failed." if checks.failed else f"All {checks.passed} checks passed.")
    return 1 if checks.failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
