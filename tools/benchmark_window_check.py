#!/usr/bin/env python3
"""Checks a benchmark's runs with a window on this machine's graphics card (Windows only): nobody sees a window, each run
ends and leaves no process, and a run whose frames something holds back says so. With programs that do not draw, it checks
that a run also ends with a script that is ended by force.

    python tools/benchmark_window_check.py --godot <editor binary> [--project project]
"""

from __future__ import annotations

import argparse
import ctypes
import json
import os
import subprocess
import sys
import tempfile
import threading
import time
from ctypes import wintypes
from pathlib import Path

import hidden_desktop
import time_limit

SCRIPT = "res://addons/gubbins/benchmark/run.gd"
BENCHMARK = "--benchmark=res://tests/benchmark_window.tres"
ENDLESS = "res://tests/endless.gd"
DESKTOP_OF_RUNS = "godotGubbins"
LIMIT_S = 180.0
ENDS_WITHIN_S = 10.0
LOOK_S = 0.1
PROCESSES = 0x2
# DESKTOP_READOBJECTS and DESKTOP_ENUMERATE.
READ_DESKTOP = 0x41
#: The reason of `frame`, `work` and `process` by condition.
HELD = {"plain": (None, None, None), "minimised": ("paced", None, None), "synced": ("paced", "paced", None), "capped": ("paced", None, None)}


class Entry(ctypes.Structure):
    _fields_ = [("size", wintypes.DWORD), ("usage", wintypes.DWORD), ("id", wintypes.DWORD), ("heap", ctypes.c_size_t), ("module", wintypes.DWORD),
                ("threads", wintypes.DWORD), ("parent", wintypes.DWORD), ("priority", wintypes.LONG), ("flags", wintypes.DWORD),
                ("name", wintypes.WCHAR * 260)]


def processes() -> dict[int, int]:
    """Every process of this machine now, each with the one that started it."""
    kernel = ctypes.WinDLL("kernel32")
    kernel.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel.Process32FirstW.argtypes = kernel.Process32NextW.argtypes = [wintypes.HANDLE, ctypes.POINTER(Entry)]
    snapshot = kernel.CreateToolhelp32Snapshot(PROCESSES, 0)
    entry = Entry(size=ctypes.sizeof(Entry))
    found: dict[int, int] = {}
    more = kernel.Process32FirstW(snapshot, ctypes.byref(entry))
    while more:
        found[entry.id] = entry.parent
        more = kernel.Process32NextW(snapshot, ctypes.byref(entry))
    kernel.CloseHandle(snapshot)
    return found


def descendants(root: int) -> set[int]:
    """The processes that `root` started, and those that they did."""
    parents = processes()
    found: set[int] = set()
    grew = True
    while grew:
        more = {process for process, parent in parents.items() if (parent == root or parent in found) and process not in found}
        found |= more
        grew = bool(more)
    return found


def visible_windows(desktop: str) -> set[int]:
    """The processes that have a visible window on `desktop`."""
    user = ctypes.WinDLL("user32")
    user.OpenDesktopW.restype = wintypes.HANDLE
    user.OpenDesktopW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    user.EnumDesktopWindows.argtypes = [wintypes.HANDLE, callback, wintypes.LPARAM]
    user.CloseDesktop.argtypes = [wintypes.HANDLE]
    handle = user.OpenDesktopW(desktop, 0, False, READ_DESKTOP)
    found: set[int] = set()
    if not handle:
        return found

    def take(window: int, _: int) -> bool:
        if user.IsWindowVisible(wintypes.HWND(window)):
            process = wintypes.DWORD()
            user.GetWindowThreadProcessId(wintypes.HWND(window), ctypes.byref(process))
            found.add(process.value)
        return True

    user.EnumDesktopWindows(handle, callback(take), 0)
    user.CloseDesktop(handle)
    return found


class Watch(threading.Thread):
    """Looks for windows of this script's processes, on the screen and on the desktop of the runs, until `stop`."""

    def __init__(self) -> None:
        super().__init__(daemon=True)
        self.seen: set[int] = set()
        self.on_screen: set[int] = set()
        self.unseen: set[int] = set()
        self.ended = threading.Event()

    def run(self) -> None:
        while not self.ended.wait(LOOK_S):
            self.seen |= descendants(os.getpid())
            self.on_screen |= visible_windows("Default") & self.seen
            self.unseen |= visible_windows(DESKTOP_OF_RUNS) & self.seen

    def stop(self) -> None:
        self.ended.set()
        self.join()


def wait_until(condition) -> bool:
    deadline = time.monotonic() + ENDS_WITHIN_S
    while time.monotonic() < deadline:
        if condition():
            return True
        time.sleep(LOOK_S)
    return condition()


def check_forced_end(options: argparse.Namespace, expect) -> None:
    """Neither program draws: one that draws must not be ended from outside."""
    script = subprocess.Popen([options.godot, "--headless", "--xr-mode", "off", "--path", str(options.project), "--script", ENDLESS, "--", "--starts-one"],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8", env=time_limit.environment(LIMIT_S),
                              creationflags=time_limit.CREATE_NO_WINDOW)
    try:
        run = next((int(line.split()[1]) for line in script.stdout if line.startswith("started ")), 0)
        began = run in processes()
    finally:
        # The engine ends with the console program that started it, and only the library ends the run.
        script.kill()
        script.wait()
    expect(began and wait_until(lambda: run not in processes()), "a run ends with a script that is ended by force", run)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", required=True)
    parser.add_argument("--project", type=Path, default=Path(__file__).resolve().parents[1] / "project")
    options = parser.parse_args(argv)
    if os.name != "nt":
        print("benchmark_window_check: only Windows has a desktop that nobody sees", file=sys.stderr)
        return 2
    failures: list[str] = []

    def expect(good: bool, what: str, more: object = "") -> None:
        print(("ok    " if good else "FAIL  ") + what + (f" ({more})" if not good else ""))
        if not good:
            failures.append(what)

    command = [options.godot, "--headless", "--path", str(options.project), "--script", SCRIPT, "--", BENCHMARK, "--windowed-runs"]
    with tempfile.TemporaryDirectory() as folder:
        report_path = Path(folder) / "window.json"
        watch = Watch()
        watch.start()
        # The script itself is on a hidden desktop too: a fault here must not put a window in front of a person either.
        code, output = hidden_desktop.run([*command, "--runs=1", f"--report={report_path.as_posix()}"], LIMIT_S)
        ended = wait_until(lambda: not descendants(os.getpid()))
        watch.stop()
        expect(code == 0, "the runs end, and the script with them", output)
        expect(not watch.on_screen, "no window opens on the screen", watch.on_screen)
        expect(len(watch.unseen) >= len(HELD), "each run has its window on the desktop that nobody sees", watch.unseen)
        expect(ended, "no process stays", descendants(os.getpid()))
        if report_path.is_file():
            report = json.loads(report_path.read_text(encoding="utf-8"))
            for run in report["runs"]:
                condition = run["condition"]
                where = report["where"][condition]
                reasons = tuple(run["figures"][figure]["reason"] for figure in ("frame", "work", "process"))
                expect(reasons == HELD[condition], f"{condition}: the held times have no value", reasons)
                expect(where["settings"]["window_shown"] is False, f"{condition}: the report says that nobody saw the window")
            print("      drawn by", where["host_settings"]["card"])

    check_forced_end(options, expect)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
