"""The time limit of a program that may draw. Nothing here ends such a program from outside: to end one in the middle of its
work can leave the driver of the graphics card in a bad state. The limit is in the environment, and each game of the sample
project that this program starts, also through another one, ends itself then (project/tests/time_limit.gd). One that
does not is only named.
"""

from __future__ import annotations

import os
import subprocess
import tempfile
import time

#: When a game must end itself, in seconds since 1970.
VARIABLE = "GUBBINS_ENDS_AT"
#: How long after its limit a program may still need for its end.
MARGIN_S = 30.0
CREATE_NO_WINDOW = 0x08000000 if os.name == "nt" else 0


def environment(limit_s: float) -> dict[str, str]:
    """This program's environment, in which each game ends itself after `limit_s` seconds, or at the earlier limit of this program."""
    ends_at = time.time() + limit_s
    return {**os.environ, VARIABLE: repr(min(ends_at, float(os.environ.get(VARIABLE, ends_at))))}


def still_runs(process_id: int, limit_s: float) -> str:
    return f"\nProcess {process_id} still runs, {MARGIN_S:g} s after its limit of {limit_s:g} s. Nothing stopped it. End it yourself."


def run(command: list[str], limit_s: float) -> tuple[int | None, str]:
    """The exit code and the output of `command`. The code is None where it still runs after its limit and the margin."""
    with tempfile.TemporaryFile() as output:
        process = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=output, stderr=subprocess.STDOUT, env=environment(limit_s),
                                   creationflags=CREATE_NO_WINDOW)
        more = ""
        try:
            process.wait(limit_s + MARGIN_S)
        except subprocess.TimeoutExpired:
            more = still_runs(process.pid, limit_s)
        output.seek(0)
        return process.returncode, output.read().decode("utf-8", errors="replace") + more
