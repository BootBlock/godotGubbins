#!/usr/bin/env python3
"""Measure what Redline costs the game it runs in: the A/B of the bench scene (project/bench).

Each condition runs in a process of its own, interleaved round by round so a drift of the machine's load falls on every
condition alike: none (Redline never made), opened-closed (made, shown, then hidden for the run), render-time (no
board: only the render-time probe a board holds while it shows the GPU time), open:<tab> (the panel shown on a tab),
overlay (the compact overlay). Each run's report gives the mean frame time and the mean main-thread work; for each
condition this tool reports the difference of the mean work from its baseline with its 95 % confidence interval
(Welch), and adds rounds until every interval is narrower than --target-ms or --max-runs is reached. A board that held
the render-time probe is compared with the render-time condition, so the probe's cost is measured on its own and the
board is judged by what it adds; every other condition is compared with none.

It passes when every interval is narrower than --target-ms, opened-closed differs from none by less than its interval,
and each shown condition's difference, less the board's own reported time, is inside its interval: nothing costs more
than the board's self time shows. It fails when a difference is outside its interval, and is inconclusive when none is
but an interval is still wider than the target after --max-runs (a busy machine): the figures then bound the cost
only to that width. The render-time line is the probe's own cost (the engine measuring the viewport's render time):
reported, never judged, and the run stops with an error when that condition did not hold the probe. The summary also
records each board's own time (its mean, the mean of each run's 99th percentile, and the worst frame) and the load the
runs ran under: the machine's memory in use, from the bench's reports, and the share of the processor busy during each
run, the bench included.

The sample project must be staged (tools/stage_project.py) and imported first. Timing figures depend on the machine
and its load: record them with the load they ran under, never assert them on shared CI runners.

Usage: redline_ab.py --godot <Godot 4.8 binary> [--runs 9] [--max-runs 30] [--target-ms 0.05]
                     [--conditions none,opened-closed,render-time,open:0,...,open:4,overlay] [--duration 20]
                     [--warm-up 3] [--out <folder for the reports and the summary>]
--resume carries on from the complete rounds already in --out, and --void-rounds leaves out rounds by their number
(those run while the machine was under memory pressure, say); further rounds replace them. It exits with 0 when the
A/B passed, 1 when it failed and 2 when it was inconclusive.
"""

from __future__ import annotations

import argparse
import ctypes
import json
import math
import statistics
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "project"

# Every tab of the default layout (addons/gubbins/layouts/full.tres) is a condition of its own.
DEFAULT_CONDITIONS = "none,opened-closed,render-time,open:0,open:1,open:2,open:3,open:4,overlay"
EXIT_CODES = {"passed": 0, "failed": 1, "inconclusive": 2}

# Student's t at 0.975 for 1 to 30 degrees of freedom; 1.96 beyond.
T_975 = [12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365, 2.306, 2.262, 2.228, 2.201, 2.179, 2.160, 2.145, 2.131,
         2.120, 2.110, 2.101, 2.093, 2.086, 2.080, 2.074, 2.069, 2.064, 2.060, 2.056, 2.052, 2.048, 2.045, 2.042]


def t_975(degrees: float) -> float:
    """Student's t at 0.975 for `degrees` of freedom (rounded down; at least 1)."""
    whole = max(1, int(math.floor(degrees)))
    return T_975[whole - 1] if whole <= len(T_975) else 1.96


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
    """A condition from its name: none, opened-closed, overlay, or open:<tab>."""
    if text.startswith("open:"):
        return Condition(text, ["--redline=open", f"--tab={int(text.split(':', 1)[1])}"])
    if text in ("none", "opened-closed", "overlay", "render-time"):
        return Condition(text, [f"--redline={text}"])
    raise ValueError(f"unknown condition {text!r}")


def difference(base: list[float], other: list[float]) -> tuple[float, float]:
    """The difference of the means (other less base) and the half-width of its 95 % interval (Welch)."""
    variance_base = statistics.variance(base) / len(base)
    variance_other = statistics.variance(other) / len(other)
    spread = variance_base + variance_other
    if spread == 0.0:
        return statistics.fmean(other) - statistics.fmean(base), 0.0
    degrees = spread ** 2 / (variance_base ** 2 / (len(base) - 1) + variance_other ** 2 / (len(other) - 1))
    return statistics.fmean(other) - statistics.fmean(base), t_975(degrees) * math.sqrt(spread)


def run_once(godot: Path, condition: Condition, options: argparse.Namespace, report: Path, load: Load) -> None:
    command = [str(godot), "--path", str(PROJECT), "res://bench/bench.tscn", "--",
               f"--duration={options.duration}", f"--warm-up={options.warm_up}", f"--report={report}",
               *condition.arguments]
    before = cpu_times()
    subprocess.run(command, check=True, timeout=options.duration + options.warm_up + 120,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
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
    redline = result.get("redline", {})
    condition.self_ms.append(float(redline.get("self_mean_usec", 0.0)) / 1000.0)
    self_figures = redline.get("self_ms", {})
    if self_figures.get("count", 0) > 0:
        condition.self_p99_ms.append(float(self_figures["p99"]))
        condition.self_worst_ms.append(float(self_figures["worst"]))
    condition.writes_per_second.append(float(redline.get("text_writes_per_second", 0.0)))
    record_probe(condition, bool(redline.get("render_time_probe", False)))
    memory = result.get("machine_memory", {})
    physical, in_use = memory.get("physical_bytes", -1), memory.get("in_use_bytes", -1)
    shown = []
    if physical > 0 and in_use >= 0:
        load.ram_percent.append(100.0 * in_use / physical)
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
    if condition.render_time_probe and condition.name != "render-time":
        probe = next((held for held in conditions if held.name == "render-time"), None)
        if probe is None:
            raise SystemExit(f"{condition.name} held the render-time probe: add the render-time condition")
        return probe
    return conditions[0]


def summarise(conditions: list[Condition]) -> dict:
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
        }
        if condition is not base:
            baseline = baseline_of(condition, conditions)
            change, half_width = difference(baseline.work_ms, condition.work_ms)
            entry.update({"against": baseline.name, "work_difference_ms": change, "interval_ms": half_width})
        summary["conditions"][condition.name] = entry
    return summary


def narrow(summary: dict, target_ms: float) -> bool:
    """Whether every interval is narrower than `target_ms`."""
    return all(entry.get("interval_ms", 0.0) < target_ms for entry in summary["conditions"].values())


def verdict(summary: dict, target_ms: float) -> tuple[str, list[str]]:
    """The A/B's outcome (passed, failed or inconclusive) and a line a condition."""
    lines, inside_all = [], True
    for name, entry in summary["conditions"].items():
        if name == summary["base"]:
            continue
        if name == "render-time":
            lines.append(f"{name:>14} - {entry['against']}: {entry['work_difference_ms']:+.4f} ms +/- "
                         f"{entry['interval_ms']:.4f} ms; the probe's own cost, not judged")
            continue
        unexplained = entry["work_difference_ms"] - entry["self_ms_mean"]
        inside = abs(unexplained) <= entry["interval_ms"] or unexplained <= 0.0
        inside_all = inside_all and inside
        lines.append(f"{name:>14} - {entry['against']}: {entry['work_difference_ms']:+.4f} ms +/- "
                     f"{entry['interval_ms']:.4f} ms; self {entry['self_ms_mean']:.4f} ms; unexplained {unexplained:+.4f} ms -> "
                     f"{'pass' if inside else 'FAIL'}; {entry['text_writes_per_second']:.1f} texts a second")
    outcome = "failed" if not inside_all else "passed" if narrow(summary, target_ms) else "inconclusive"
    if outcome == "inconclusive":
        lines.append(f"an interval is still {target_ms:.4f} ms or wider: the cost is bounded only to its interval")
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
        if rounds >= max(options.runs, 2):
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
    summary["load"] = load.summary()
    outcome, lines = verdict(summary, options.target_ms)
    summary["outcome"] = outcome
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8", newline="\n")
    print("\n".join(lines))
    print(f"{outcome.upper()} after {rounds} rounds; reports in {out}")
    return EXIT_CODES[outcome]


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
