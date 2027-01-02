#!/usr/bin/env python3
"""Measure what Redline costs the game it runs in: the A/B of the bench scene (project/bench).

Each condition runs in a process of its own, interleaved round by round so a drift of the machine's load falls on every
condition alike: none (Redline never made), opened-closed (made, shown, then hidden for the run), render-time (no
board: only the render-time probe a board holds while it shows the GPU time), diagnosis (no board: the shared diagnosis
runs, as while an agent asks for its findings; it is not in the default list), open:<tab> (the panel shown on a tab),
overlay (the compact overlay). Each run's report gives the mean frame time and the mean main-thread work. The
comparison is paired: in each round, a condition's work less its baseline's work in the same round, so a drift of the
load between rounds cancels. Each condition reports the Hodges-Lehmann estimate of those differences (the median of
their Walsh averages) with its 95 % interval from the signed-rank test, which a stalled run in one round moves by a few
places at most rather than widening every interval (a Welch interval of unpaired means is as wide as its worst run).
It adds rounds until every interval is narrower than +/- --target-ms or --max-runs is reached. A board that held the
render-time probe is compared with the render-time condition, so the probe's cost is measured on its own and the board
is judged by what it adds; every other condition, the diagnosis with all that it holds included, is compared with none.

Each board's work is also taken less its own reported time, round by round: the work its self time does not explain.
The A/B fails when that interval lies wholly above zero for any board (opened-closed included, whose self time is
none): something costs more than the board's self time shows. It passes when no board fails and every interval is
narrower than the target, and is inconclusive when none fails but an interval is still wider after --max-runs (a busy
machine): the figures then bound the cost only to that width. The render-time line is the probe's own cost (the engine
measuring the viewport's render time): reported, never judged, and the run stops with an error when that condition
did not hold the probe. Each line also splits the difference between the work's parts (physics, the process step and
the draw), which says where a cost fell. --max-fps caps each run's frame rate as a game would (uncapped by default):
uncapped, the graphics card is saturated and the draw waits for it, so one more thing drawn a frame can cost the main
thread a wait that a paced game never sees. The summary also records each board's own time (its mean, the mean of
each run's 99th percentile, and the worst frame) and the load the runs ran under: the machine's memory in use, from
the bench's reports, and the share of the processor busy during each run, the bench included.

The sample project must be staged (tools/stage_project.py) and imported first. Timing figures depend on the machine
and its load: record them with the load they ran under, never assert them on shared CI runners.

Usage: redline_ab.py --godot <Godot 4.8 binary> [--runs 9] [--max-runs 30] [--target-ms 0.05]
                     [--conditions none,opened-closed,render-time,open:0,...,open:5,overlay] [--duration 20]
                     [--warm-up 3] [--max-fps 0] [--out <folder for the reports and the summary>]
--resume carries on from the complete rounds already in --out, and --void-rounds leaves out rounds by their number
(those run while the machine was under memory pressure, say); further rounds replace them. It exits with 0 when the
A/B passed, 1 when it failed and 2 when it was inconclusive.
"""

from __future__ import annotations

import argparse
import ctypes
import json
import statistics
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

import time_limit

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "project"

# Every tab of the default layout (addons/gubbins/layouts/full.tres) is a condition of its own.
# These have no board, so there is no self time to judge them by: their cost is reported only.
WITHOUT_BOARD = ("render-time", "diagnosis")
DEFAULT_CONDITIONS = "none,opened-closed,render-time,open:0,open:1,open:2,open:3,open:4,open:5,overlay"
EXIT_CODES = {"passed": 0, "failed": 1, "inconclusive": 2}
# The parts of the main thread's work each bench report gives, by their keys there: a cost's split between them says
# where it fell (the board's process step, or the engine's draw of what the board made).
WORK_PARTS = ("physics_ms", "process_ms", "draw_ms")

# The fewest rounds whose interval can be bounded at 95 %: with five, even the widest (all the Walsh averages) covers
# only 1 - 2/32 of the time.
MIN_ROUNDS = 6


def signed_rank_critical(rounds: int) -> int:
    """The critical value of Wilcoxon's signed-rank statistic T for a two-sided 95 % interval from `rounds` paired
    differences: the largest c with P(T <= c) <= 0.025 when there is no difference, from T's exact distribution (the
    count of subsets of the ranks 1..n with each sum). It is the value the published tables give (n = 20: 52), and
    the interval drops that many Walsh averages at each end."""
    if rounds < MIN_ROUNDS:
        raise ValueError(f"{rounds} rounds cannot bound a 95 % interval: run at least {MIN_ROUNDS}")
    counts = [1]
    for rank in range(1, rounds + 1):
        counts = [(counts[total] if total < len(counts) else 0) + (counts[total - rank] if total >= rank else 0)
                  for total in range(len(counts) + rank)]
    limit, below, critical = 0.025 * 2 ** rounds, counts[0], 0
    while below + counts[critical + 1] <= limit:
        critical += 1
        below += counts[critical]
    return critical


@dataclass(frozen=True)
class Paired:
    """A paired comparison: the Hodges-Lehmann estimate of the per-round differences (the median of their Walsh
    averages) and its 95 % interval from the signed-rank test. One round's stalled run moves only the Walsh averages
    it is part of, so it can shift the bounds by a few places but never widen the interval to its own size."""
    estimate: float
    low: float
    high: float

    def as_dict(self) -> dict:
        return {"estimate": self.estimate, "low": self.low, "high": self.high}


def paired(differences: list[float]) -> Paired:
    """The estimate and 95 % interval of `differences`, one a round."""
    walsh = sorted((first + second) / 2.0 for index, first in enumerate(differences) for second in differences[index:])
    dropped = signed_rank_critical(len(differences))
    return Paired(statistics.median(walsh), walsh[dropped], walsh[len(walsh) - 1 - dropped])


@dataclass
class Condition:
    name: str
    arguments: list[str]
    work_ms: list[float] = field(default_factory=list)
    frame_ms: list[float] = field(default_factory=list)
    self_ms: list[float] = field(default_factory=list)
    self_p99_ms: list[float] = field(default_factory=list)
    self_worst_ms: list[float] = field(default_factory=list)
    writes_per_second: list[float] = field(default_factory=list)
    parts_ms: dict[str, list[float]] = field(default_factory=lambda: {part: [] for part in WORK_PARTS})
    render_time_probe: bool | None = None


@dataclass
class Load:
    """The load the runs ran under: the machine's memory in use and the share of the processor busy, a value a run."""
    ram_percent: list[float] = field(default_factory=list)
    cpu_percent: list[float] = field(default_factory=list)

    def summary(self) -> dict:
        def span(values: list[float]) -> dict:
            return {"min": min(values), "mean": statistics.fmean(values), "max": max(values)} if values else {}
        return {"ram_in_use_percent": span(self.ram_percent), "cpu_busy_percent": span(self.cpu_percent)}


def cpu_times() -> tuple[float, float] | None:
    """The machine's idle and total processor time so far, in its own units, or None where it cannot be read."""
    if sys.platform == "win32":
        idle, kernel, user = (ctypes.c_ulonglong(), ctypes.c_ulonglong(), ctypes.c_ulonglong())
        if not ctypes.windll.kernel32.GetSystemTimes(ctypes.byref(idle), ctypes.byref(kernel), ctypes.byref(user)):
            return None
        # The kernel time includes the idle time.
        return float(idle.value), float(kernel.value + user.value)
    try:
        values = [float(value) for value in Path("/proc/stat").read_text(encoding="ascii").split("\n", 1)[0].split()[1:]]
    except (OSError, ValueError):
        return None
    # user, nice, system, idle, iowait, ...: idle and iowait are the time the processors were not busy.
    return values[3] + values[4], sum(values)


def busy_percent(before: tuple[float, float] | None, after: tuple[float, float] | None) -> float | None:
    """The share of the processor busy between two `cpu_times` readings, or None when either is missing."""
    if before is None or after is None or after[1] <= before[1]:
        return None
    return 100.0 * (1.0 - (after[0] - before[0]) / (after[1] - before[1]))


def record_probe(condition: Condition, held: bool) -> None:
    """Records whether a run of `condition` held the render-time probe. The render-time condition must hold it in every
    run, and any other condition must do the same in every run, or its comparison would mix two baselines."""
    if condition.name == "render-time" and not held:
        raise SystemExit("the render-time condition did not hold the render-time probe: it measured nothing")
    if condition.render_time_probe is not None and condition.render_time_probe != held:
        raise SystemExit(f"{condition.name} held the render-time probe in some runs and not in others")
    condition.render_time_probe = held


def parse_condition(text: str) -> Condition:
    """A condition from its name: none, opened-closed, overlay, render-time, diagnosis, or open:<tab>."""
    if text.startswith("open:"):
        return Condition(text, ["--redline=open", f"--tab={int(text.split(':', 1)[1])}"])
    if text in ("none", "opened-closed", "overlay", *WITHOUT_BOARD):
        return Condition(text, [f"--redline={text}"])
    raise ValueError(f"unknown condition {text!r}")


def run_once(godot: Path, condition: Condition, options: argparse.Namespace, report: Path, load: Load) -> None:
    command = [str(godot), "--path", str(PROJECT), "res://bench/bench.tscn", "--",
               f"--duration={options.duration}", f"--warm-up={options.warm_up}", f"--report={report}",
               f"--max-fps={options.max_fps}", *condition.arguments]
    before = cpu_times()
    code, output = time_limit.run(command, options.duration + options.warm_up + 120)
    if code != 0:
        raise SystemExit(f"a run of {condition.name} failed with the exit code {code}:\n{output[-2000:]}")
    busy = busy_percent(before, cpu_times())
    result = json.loads(report.read_text(encoding="utf-8"))
    if busy is not None:
        # Kept in the report, so a resumed A/B reads the load each run ran under.
        result["cpu_busy_percent"] = busy
        report.write_text(json.dumps(result, indent="\t"), encoding="utf-8", newline="\n")
    record_report(condition, result, load)


def record_report(condition: Condition, result: dict, load: Load) -> None:
    """Adds one bench report's figures to `condition`, and the load it ran under to `load`."""
    condition.work_ms.append(float(result["work_ms"]["mean"]))
    condition.frame_ms.append(float(result["frame_ms"]["mean"]))
    for part, values in condition.parts_ms.items():
        values.append(float(result[part]["mean"]))
    redline = result.get("redline", {})
    condition.self_ms.append(float(redline.get("self_mean_usec", 0.0)) / 1000.0)
    self_figures = redline.get("self_ms", {})
    if self_figures.get("count", 0) > 0:
        condition.self_p99_ms.append(float(self_figures["p99"]))
        condition.self_worst_ms.append(float(self_figures["worst"]))
    condition.writes_per_second.append(float(redline.get("text_writes_per_second", 0.0)))
    record_probe(condition, bool(redline.get("render_time_probe", False)))
    memory = result.get("machine_memory", {})
    physical, free = memory.get("physical_bytes", -1), memory.get("physical_free_bytes", -1)
    shown = []
    if physical > 0 and free >= 0:
        load.ram_percent.append(100.0 * (physical - free) / physical)
        shown.append(f"RAM {load.ram_percent[-1]:.0f} %")
    busy = result.get("cpu_busy_percent")
    if busy is not None:
        load.cpu_percent.append(float(busy))
        shown.append(f"CPU {busy:.0f} %")
    print(f"  {condition.name:>14}: work {condition.work_ms[-1]:.3f} ms, frame {condition.frame_ms[-1]:.3f} ms, "
          f"self {condition.self_ms[-1]:.4f} ms ({', '.join(shown) or 'load unknown'})", flush=True)


def baseline_of(condition: Condition, conditions: list[Condition]) -> Condition:
    """What `condition` is compared with: the render-time probe alone when a board held that probe (so the board is
    judged by its own cost, and the probe by its own condition), else the base."""
    if condition.render_time_probe and condition.name not in WITHOUT_BOARD:
        probe = next((held for held in conditions if held.name == "render-time"), None)
        if probe is None:
            raise SystemExit(f"{condition.name} held the render-time probe: add the render-time condition")
        return probe
    return conditions[0]


def per_round(mine: list[float], theirs: list[float]) -> list[float]:
    """Each round's value of `mine` less that of `theirs`: both hold one value a kept round, in the same order."""
    return [first - second for first, second in zip(mine, theirs, strict=True)]


def round_differences(condition: Condition, baseline: Condition) -> tuple[list[float], list[float]]:
    """Each round's difference of the mean work (`condition` less `baseline`, both run in that round), and the same less
    the board's own time in that round: the work the board's self time does not explain."""
    work = per_round(condition.work_ms, baseline.work_ms)
    return work, per_round(work, condition.self_ms)


def summarise(conditions: list[Condition]) -> dict:
    """Each condition's means and, for all but the base, its paired comparison with its baseline. The lists of every
    condition hold one value a kept round, in the same order, so the n-th values of two conditions ran in one round."""
    base = conditions[0]
    summary = {"base": base.name, "runs": len(base.work_ms), "conditions": {}}
    for condition in conditions:
        entry = {
            "work_ms_mean": statistics.fmean(condition.work_ms),
            "frame_ms_mean": statistics.fmean(condition.frame_ms),
            "self_ms_mean": statistics.fmean(condition.self_ms),
            "self_ms_p99_mean": statistics.fmean(condition.self_p99_ms) if condition.self_p99_ms else 0.0,
            "self_ms_worst": max(condition.self_worst_ms, default=0.0),
            "text_writes_per_second": statistics.fmean(condition.writes_per_second),
            "parts_ms_mean": {part: statistics.fmean(values) for part, values in condition.parts_ms.items()},
        }
        if condition is not base:
            baseline = baseline_of(condition, conditions)
            work, unexplained = round_differences(condition, baseline)
            entry.update({"against": baseline.name, "work_difference_ms": paired(work).as_dict(),
                          "unexplained_ms": paired(unexplained).as_dict(),
                          "parts_difference_ms": {part: paired(per_round(values, baseline.parts_ms[part])).as_dict()
                                                  for part, values in condition.parts_ms.items()}})
        summary["conditions"][condition.name] = entry
    return summary


def judged(name: str) -> bool:
    """Whether a condition is judged: every one but those without a board."""
    return name not in WITHOUT_BOARD


def half_width(interval: dict) -> float:
    return (interval["high"] - interval["low"]) / 2.0


def narrow(summary: dict, target_ms: float) -> bool:
    """Whether every interval is narrower than +/- `target_ms`."""
    return all(half_width(entry[key]) < target_ms for entry in summary["conditions"].values()
               for key in ("work_difference_ms", "unexplained_ms") if key in entry)


def verdict(summary: dict, target_ms: float) -> tuple[str, list[str]]:
    """The A/B's outcome (passed, failed or inconclusive) and a line a condition. A condition fails when its whole
    interval of unexplained work is above zero: it costs more than the board's self time shows, at 95 %."""
    def shown(interval: dict) -> str:
        return f"{interval['estimate']:+.4f} ms [{interval['low']:+.4f}, {interval['high']:+.4f}]"

    lines, failed = [], False
    for name, entry in summary["conditions"].items():
        if name == summary["base"]:
            continue
        line = f"{name:>14} - {entry['against']}: {shown(entry['work_difference_ms'])}"
        split = "; ".join(f"{part.removesuffix('_ms')} {shown(interval)}"
                          for part, interval in entry["parts_difference_ms"].items())
        if not judged(name):
            lines.append(f"{line}; its whole cost, not judged\n{'':>17}{split}")
            continue
        over = entry["unexplained_ms"]["low"] > 0.0
        failed = failed or over
        lines.append(f"{line}; self {entry['self_ms_mean']:.4f} ms; unexplained {shown(entry['unexplained_ms'])} -> "
                     f"{'FAIL' if over else 'pass'}; {entry['text_writes_per_second']:.1f} texts a second\n"
                     f"{'':>17}{split}")
    outcome = "failed" if failed else "passed" if narrow(summary, target_ms) else "inconclusive"
    if outcome == "inconclusive":
        lines.append(f"an interval is still +/- {target_ms:.4f} ms or wider: the cost is bounded only to its interval")
    return outcome, lines


def report_path(out: Path, condition: Condition, index: int) -> Path:
    return out / f"{condition.name.replace(':', '-')}-{index}.json"


def resume(out: Path, conditions: list[Condition], void: set[int], load: Load) -> tuple[int, int]:
    """Reads the complete rounds already in `out` (a round is complete when every condition has its report), skipping
    the `void` ones, and answers the last complete round's index and how many rounds it kept. A partial round after
    them is run again: its conditions ran in a rotated order, so keeping part of it would favour some conditions."""
    index, kept = 0, 0
    while all(report_path(out, condition, index + 1).is_file() for condition in conditions):
        index += 1
        if index in void:
            continue
        for condition in conditions:
            record_report(condition, json.loads(report_path(out, condition, index).read_text(encoding="utf-8")), load)
        kept += 1
    return index, kept


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", type=Path, required=True)
    parser.add_argument("--runs", type=int, default=9)
    parser.add_argument("--max-runs", type=int, default=30)
    parser.add_argument("--target-ms", type=float, default=0.05)
    parser.add_argument("--conditions", default=DEFAULT_CONDITIONS)
    parser.add_argument("--duration", type=float, default=20.0)
    parser.add_argument("--warm-up", type=float, default=3.0)
    parser.add_argument("--out", type=Path, default=None)
    parser.add_argument("--max-fps", type=int, default=0,
                        help="cap each run's frame rate (0, the default, leaves it uncapped)")
    parser.add_argument("--resume", action="store_true",
                        help="carry on from the complete rounds already in --out")
    parser.add_argument("--void-rounds", default="",
                        help="rounds to leave out (e.g. ones run while the machine was under memory pressure); "
                             "further rounds replace them")
    options = parser.parse_args(argv)
    if options.resume and options.out is None:
        parser.error("--resume needs the --out of the A/B it carries on")
    void = {int(index) for index in options.void_rounds.split(",") if index.strip()}
    conditions = [parse_condition(name.strip()) for name in options.conditions.split(",")]
    if conditions[0].name != "none":
        parser.error("the first condition is the base and must be none")
    out = options.out or Path(tempfile.mkdtemp(prefix="redline-ab-"))
    out.mkdir(parents=True, exist_ok=True)
    load = Load()
    index, rounds = resume(out, conditions, void, load) if options.resume else (0, 0)
    if rounds:
        print(f"resumed {rounds} rounds from {out}; left out {sorted(void)}", flush=True)
    while True:
        if rounds >= max(options.runs, MIN_ROUNDS):
            summary = summarise(conditions)
            if narrow(summary, options.target_ms) or rounds >= options.max_runs:
                break
        index += 1
        if index in void:
            continue
        rounds += 1
        print(f"round {index}", flush=True)
        # Each round rotates the order, so no condition always runs first after a quiet spell.
        shift = (index - 1) % len(conditions)
        for condition in conditions[shift:] + conditions[:shift]:
            run_once(options.godot, condition, options, report_path(out, condition, index), load)
    summary["void_rounds"] = sorted(void)
    summary["target_ms"] = options.target_ms
    summary["max_fps"] = options.max_fps
    summary["load"] = load.summary()
    outcome, lines = verdict(summary, options.target_ms)
    summary["outcome"] = outcome
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8", newline="\n")
    print("\n".join(lines))
    print(f"{outcome.upper()} after {rounds} rounds; reports in {out}")
    return EXIT_CODES[outcome]


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
