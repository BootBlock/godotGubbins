#!/usr/bin/env python3
"""Check a Chrome trace a capture wrote against the Trace Event Format (the JSON object form Perfetto and
chrome://tracing open) and the order the suite writes it in.

It fails on: a top level that is not an object with a `traceEvents` list, or a `displayTimeUnit` other than `ms` or
`ns`; an event missing a field the format requires (`name`, `ph`, `ts`, `pid`, `tid`), with a phase the suite does not
write (`M`, `X`, `C`), or with a field of the wrong type; a complete event (`X`) with no `dur` or a negative one; a
counter (`C`) or metadata (`M`) event with no `args` object, or a counter value that is not a number; metadata after
the first other event; an event out of `ts` order; and, on one thread, a complete event that starts inside another
and ends after it (the format's nesting rule: one inside another ends no later than it).

Usage: trace_check.py <trace.json>
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

PHASES = {"M", "X", "C"}
REQUIRED = ("name", "ph", "ts", "pid", "tid")


def is_number(value: object) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def problems(trace: object, limit: int = 20) -> list[str]:
    """The first `limit` ways `trace` (parsed JSON) breaks the format or the suite's order; empty when it holds."""
    found: list[str] = []

    def fail(message: str) -> bool:
        found.append(message)
        return len(found) >= limit

    if not isinstance(trace, dict) or not isinstance(trace.get("traceEvents"), list):
        return ["the top level is not an object with a traceEvents list"]
    if trace.get("displayTimeUnit", "ms") not in ("ms", "ns"):
        fail(f"displayTimeUnit is {trace.get('displayTimeUnit')!r}, not ms or ns")

    metadata_done = False
    last_ts: float | None = None
    # Each thread's open complete events, as their end times, innermost last.
    open_ends: dict[tuple[object, object], list[float]] = {}
    for index, event in enumerate(trace["traceEvents"]):
        where = f"event {index}"
        if not isinstance(event, dict):
            if fail(f"{where} is not an object"):
                break
            continue
        missing = [field for field in REQUIRED if field not in event]
        if missing:
            if fail(f"{where} lacks {', '.join(missing)}"):
                break
            continue
        phase = event["ph"]
        if phase not in PHASES:
            if fail(f"{where} has the phase {phase!r}"):
                break
            continue
        if not isinstance(event["name"], str) or not is_number(event["ts"]) or not isinstance(event["pid"], int) \
                or not isinstance(event["tid"], int):
            if fail(f"{where} has a field of the wrong type"):
                break
            continue
        if phase == "M":
            if metadata_done and fail(f"{where} is metadata after other events"):
                break
            if not isinstance(event.get("args"), dict) and fail(f"{where} is metadata with no args"):
                break
            continue
        metadata_done = True
        ts = float(event["ts"])
        if last_ts is not None and ts < last_ts and fail(f"{where} at ts {ts} comes after ts {last_ts}"):
            break
        last_ts = ts if last_ts is None else max(last_ts, ts)
        if phase == "C":
            args = event.get("args")
            if not isinstance(args, dict) or not args or not all(is_number(value) for value in args.values()):
                if fail(f"{where} is a counter without numeric args"):
                    break
            continue
        duration = event.get("dur")
        if not is_number(duration) or duration < 0:
            if fail(f"{where} is a complete event with no duration, or a negative one"):
                break
            continue
        end = ts + float(duration)
        stack = open_ends.setdefault((event["pid"], event["tid"]), [])
        while stack and stack[-1] <= ts:
            stack.pop()
        if stack and end > stack[-1]:
            if fail(f"{where} ({event['name']}) starts inside an event of its thread and ends after it"):
                break
            continue
        stack.append(end)
    return found


def main(argv: list[str]) -> int:
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    path = Path(argv[0])
    try:
        trace = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        print(f"{path.name}: not read as JSON: {error}", file=sys.stderr)
        return 1
    found = problems(trace)
    if found:
        print(f"{path.name} breaks the Trace Event Format:", file=sys.stderr)
        for line in found:
            print(f"  {line}", file=sys.stderr)
        return 1
    print(f"{path.name}: {len(trace['traceEvents'])} events, every one well formed, in order and nested.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
