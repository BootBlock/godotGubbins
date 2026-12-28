#!/usr/bin/env python3
"""Check the link for agents from outside: a real client asks a real, headless game (project/tests/remote/game.gd).

The regressions it catches: a thread, a session file, a pipe or a log listener in a game that nobody opened a link for; an
editor that opens one; a session file with a wrong value, or with its token after the game ended; the file of a game that
was killed never ended; a game that hands the request for a link on to the programs it starts; errors, warnings, a
script's stack or an error of another thread missing from the log; the user's name in a reply; and a `status` or `logs`
that waits for a main thread that sleeps.

Usage: remote_check.py --godot <editor binary> --probe <gubbins_remote_probe> [--project <folder>]
The project is staged and imported. It runs one engine at a time and exits with 0 when every check passed.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VARIABLE = "GUBBINS_PITWALL"
# Longer than any start or end takes, also on a busy machine: every wait ends as soon as what it waits for comes.
HUNG_S = 90.0
# The main thread sleeps longer than two answers together may take. An answer needs the 2 s that the desk waits, and the
# start of the client, which a busy machine makes long.
SLEEP_MS = 12000
MOST_ANSWER_S = 5.0
# A log file as a person may give it, from the project's folder. The engine's own folder there is in no repository.
RELATIVE_LOG = ".godot/remote_check.log"
# The redactor leaves a name that names nobody, and a build machine's account has one, so the game gets this name.
USER_NAME = "marigold"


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


class Game:
    """A run of the small game. It ends with the `with` block."""

    def __init__(self, options: argparse.Namespace, folder: Path, name: str, asked: bool, log_file: str = "") -> None:
        self.probe_path = options.probe
        self.signals = folder / name
        self.output = folder / f"{name}.txt"
        self.log_file = log_file or str(folder / f"{name}.log")
        environment = {key: value for key, value in os.environ.items() if key != VARIABLE}
        environment["USERNAME" if os.name == "nt" else "USER"] = USER_NAME
        if asked:
            environment[VARIABLE] = "1"
        # The process of the game itself. Godot's console program on Windows only starts it, so the end is for both.
        self.process_id = 0
        with self.output.open("w", encoding="utf-8") as output:
            self.process = subprocess.Popen(
                [options.godot, "--headless", "--xr-mode", "off", "--log-file", self.log_file, "--path", str(options.project), "--script",
                 # By its full path, which must not reach a client.
                 str(options.project / "tests/remote/game.gd"), "--", f"--signals={self.signals}", f"--sleep-ms={SLEEP_MS}"],
                stdout=output, stderr=subprocess.STDOUT, env=environment)

    def __enter__(self) -> "Game":
        return self

    def __exit__(self, *_: object) -> None:
        if self.process.poll() is None:
            if os.name == "nt":
                subprocess.run(["taskkill", "/F", "/T", "/PID", str(self.process.pid)], capture_output=True)
            else:
                self.process.kill()
        self.process.wait(HUNG_S)

    def give_signal(self, name: str) -> None:
        Path(f"{self.signals}.{name}").touch()

    def ready(self) -> dict:
        """What the game printed of the link once it ran."""
        deadline = time.monotonic() + HUNG_S
        while time.monotonic() < deadline and self.process.poll() is None:
            for line in self.output.read_text(encoding="utf-8", errors="replace").splitlines():
                if line.startswith("READY "):
                    seen = json.loads(line[len("READY "):])
                    self.process_id = int(seen["process_id"])
                    return seen
            time.sleep(0.05)
        raise SystemExit("The game did not start:\n" + self.output.read_text(encoding="utf-8", errors="replace"))

    def probe(self, *arguments: str) -> tuple[int, object]:
        command, *rest = arguments
        result = subprocess.run([self.probe_path, command, str(self.process_id), *rest], capture_output=True,
                                encoding="utf-8", timeout=HUNG_S)
        return result.returncode, json.loads(result.stdout) if result.stdout else None

    def ask(self, call: str, **arguments: object) -> dict:
        code, reply = self.probe("ask", json.dumps({"id": 7, "call": call, "arguments": arguments}))
        return reply if code == 0 else {"ok": False, "exit": code, "fields": {}, "text": ""}


def pipes() -> list[str]:
    """The names of the open links, where the system lists them."""
    return [name for name in os.listdir("//./pipe/") if name.startswith("godotGubbins-")] if os.name == "nt" else []


def check_off(checks: Checks, options: argparse.Namespace, folder: Path) -> None:
    before = pipes()
    with Game(options, folder, "off", asked=False) as game:
        seen = game.ready()
        checks.expect(not seen["open"] and seen["id"] == "", "a game that nobody asks opens no link", seen)
        checks.expect(not seen["listener"], "and has no listener of the log", seen)
        threads = game.probe("threads")[1]
        checks.expect(threads["all"] > 0 and threads["link"] == 0, "and no thread", threads)
        checks.expect(game.probe("file")[0] == 3, "and no session file", game.probe("file"))
        checks.expect(set(pipes()) <= set(before), "and no pipe", pipes())


def check_editor(checks: Checks, options: argparse.Namespace) -> None:
    result = subprocess.run([options.godot, "--headless", "--path", str(options.project), "--import"],
                            capture_output=True, encoding="utf-8", errors="replace", timeout=HUNG_S * 4,
                            env={**os.environ, VARIABLE: "1"})
    checks.expect("link for agents" not in result.stdout + result.stderr, "the editor opens no link", result.stdout[-500:])


def check_killed(options: argparse.Namespace, folder: Path) -> Game:
    """A game that was killed, whose file the next game must end."""
    with Game(options, folder, "killed", asked=True, log_file=RELATIVE_LOG) as game:
        game.ready()
    return game


def check_open(checks: Checks, options: argparse.Namespace, folder: Path, killed: Game) -> None:
    left = killed.probe("file")[1] or {}
    checks.expect(left.get("token") == "64", "a game that was killed leaves its file as it was", left)
    log_file = options.project / RELATIVE_LOG
    checks.expect(Path(left.get("log_file", "")) == log_file and log_file.is_file(), "a relative log file is found", left)
    log_file.unlink(missing_ok=True)
    with Game(options, folder, "open", asked=True) as game:
        seen = game.ready()
        checks.expect(seen["open"] and seen["id"].startswith("game-"), "the link has the script's name", seen)
        checks.expect(not seen["asked"], "a program that the game starts is not asked for a link", seen)
        threads = game.probe("threads")[1]
        checks.expect(threads["link"] == 1, "one thread serves the link", threads)
        gone = killed.probe("file")[1] or {}
        checks.expect(gone.get("token") == "0" and gone.get("ended", 0) > 0, "the next game ends the file of a killed one", gone)

        file = game.probe("file")[1] or {}
        checks.expect(file.get("id") == seen["id"], "the file has the game's name", file)
        checks.expect(file.get("scene") == "res://tests/remote/game.gd", "and what it was started with", file)
        checks.expect(Path(file.get("project", ".")) == options.project, "and its project", file)
        checks.expect(Path(file.get("log_file", "")) == Path(game.log_file) and Path(game.log_file).is_file(), "and its log", file)
        checks.expect(file.get("version") == (ROOT / "VERSION").read_text(encoding="utf-8").strip(), "and its version", file)

        status = game.ask("status")
        fields = status["fields"]
        checks.expect(status["ok"] and fields.get("state") == "running", "the game says that it runs", status)
        checks.expect(fields.get("scene") == "Harbour" and fields.get("frame", 0) > 0, "and its scene and frame", status)
        checks.expect(fields.get("errors") == 2 and fields.get("warnings") == 1, "and counts its problems", status)

        problems = game.ask("logs")
        text = problems["text"]
        checks.expect("warning: planted warning" in text, "the log has the warning", problems)
        checks.expect("_plant_script_error (res://tests/remote/game.gd:" in text, "and the error's stack", problems)
        checks.expect("error (other thread): planted in a thread" in text, "and the thread's error", problems)
        checks.expect("planted output" not in text, "and no output unless it is asked for", problems)
        whole = game.ask("logs", kinds=["error", "warning", "output"])
        checks.expect("planted output of <user>" in whole["text"], "the user's name is removed from the output", whole)
        checks.expect(USER_NAME not in json.dumps(whole), "and from the whole reply", whole)
        later = game.ask("logs", kinds=["error", "warning", "output"], after=whole["fields"].get("next", 0))
        checks.expect(later["ok"] and later["text"] == "", "what was read does not come again", later)

        game.give_signal("sleep")
        time.sleep(0.5)
        for call, state in (("status", "not_answering"), ("logs", None)):
            began = time.monotonic()
            reply = game.ask(call)
            took = time.monotonic() - began
            checks.expect(reply["ok"] and reply["fields"].get("state") == state,
                          f"`{call}` answers while the main thread sleeps", reply)
            checks.expect(took < MOST_ANSWER_S, f"`{call}` answers in {MOST_ANSWER_S} s", took)
        deadline = time.monotonic() + HUNG_S
        while game.ask("status")["fields"].get("state") != "running" and time.monotonic() < deadline:
            time.sleep(0.2)
        checks.expect(game.ask("status")["fields"].get("state") == "running", "and the game answers again after it")

        game.give_signal("quit")
        try:
            code = game.process.wait(HUNG_S)
        except subprocess.TimeoutExpired:
            code = None
        checks.expect(code == 0, "the game ends well with an open link", code)
        ended = game.probe("file")[1] or {}
        checks.expect(ended.get("token") == "0" and ended.get("ended", 0) > 0, "its file says that it ended", ended)
        checks.expect(not [name for name in pipes() if seen["id"] in name], "and its pipe is gone", pipes())


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--probe", required=True)
    parser.add_argument("--project", type=Path, default=ROOT / "project")
    options = parser.parse_args(argv)
    options.project = options.project.resolve()
    checks = Checks()
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(temporary)
        check_off(checks, options, folder)
        check_editor(checks, options)
        check_open(checks, options, folder, check_killed(options, folder))
    print(f"{checks.failed} check(s) failed." if checks.failed else f"All {checks.passed} checks passed.")
    return 1 if checks.failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
