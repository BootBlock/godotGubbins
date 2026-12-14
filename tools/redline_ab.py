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

It passes when opened-closed differs from none by less than its interval, and each shown condition's difference, less
the board's own reported time, is inside its interval: nothing costs more than the board's self time shows. The
render-time line is the probe's own cost (the engine measuring the viewport's render time): reported, never judged.

The sample project must be staged (tools/stage_project.py) and imported first. Timing figures depend on the machine
and its load: record them with the load they ran under, never assert them on shared CI runners.

Usage: redline_ab.py --godot <Godot 4.8 binary> [--runs 9] [--max-runs 30] [--target-ms 0.05]
                     [--conditions none,opened-closed,render-time,open:0,overlay] [--duration 20] [--warm-up 3]
                     [--out <folder for the reports and the summary>]
"""

from __future__ import annotations

import argparse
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
    writes_per_second: list[float] = field(default_factory=list)
    render_time_probe: bool = False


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


def run_once(godot: Path, condition: Condition, options: argparse.Namespace, report: Path) -> None:
    command = [str(godot), "--path", str(PROJECT), "res://bench/bench.tscn", "--",
               f"--duration={options.duration}", f"--warm-up={options.warm_up}", f"--report={report}",
               *condition.arguments]
    subprocess.run(command, check=True, timeout=options.duration + options.warm_up + 120,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    result = json.loads(report.read_text(encoding="utf-8"))
    condition.work_ms.append(float(result["work_ms"]["mean"]))
    condition.frame_ms.append(float(result["frame_ms"]["mean"]))
    redline = result.get("redline", {})
    condition.self_ms.append(float(redline.get("self_mean_usec", 0.0)) / 1000.0)
    condition.writes_per_second.append(float(redline.get("text_writes_per_second", 0.0)))
    condition.render_time_probe = condition.render_time_probe or bool(redline.get("render_time_probe", False))
    memory = result.get("machine_memory", {})
    physical, in_use = memory.get("physical_bytes", -1), memory.get("in_use_bytes", -1)
    load = f"RAM {100.0 * in_use / physical:.0f} %" if physical > 0 and in_use >= 0 else "RAM unknown"
    print(f"  {condition.name:>14}: work {condition.work_ms[-1]:.3f} ms, frame {condition.frame_ms[-1]:.3f} ms, "
          f"self {condition.self_ms[-1]:.4f} ms ({load})", flush=True)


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
            "text_writes_per_second": statistics.fmean(condition.writes_per_second),
        }
        if condition is not base:
            baseline = baseline_of(condition, conditions)
            change, half_width = difference(baseline.work_ms, condition.work_ms)
            entry.update({"against": baseline.name, "work_difference_ms": change, "interval_ms": half_width})
        summary["conditions"][condition.name] = entry
    return summary


def verdict(summary: dict) -> tuple[bool, list[str]]:
    lines, passed = [], True
    for name, entry in summary["conditions"].items():
        if name == summary["base"]:
            continue
        if name == "render-time":
            lines.append(f"{name:>14} - {entry['against']}: {entry['work_difference_ms']:+.4f} ms +/- "
                         f"{entry['interval_ms']:.4f} ms; the probe's own cost, not judged")
            continue
        unexplained = entry["work_difference_ms"] - entry["self_ms_mean"]
        inside = abs(unexplained) <= entry["interval_ms"] or unexplained <= 0.0
        passed = passed and inside
        lines.append(f"{name:>14} - {entry['against']}: {entry['work_difference_ms']:+.4f} ms +/- "
                     f"{entry['interval_ms']:.4f} ms; self {entry['self_ms_mean']:.4f} ms; unexplained {unexplained:+.4f} ms -> "
                     f"{'pass' if inside else 'FAIL'}; {entry['text_writes_per_second']:.1f} texts a second")
    return passed, lines


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", type=Path, required=True)
    parser.add_argument("--runs", type=int, default=9)
    parser.add_argument("--max-runs", type=int, default=30)
    parser.add_argument("--target-ms", type=float, default=0.05)
    parser.add_argument("--conditions", default="none,opened-closed,render-time,open:0,overlay")
    parser.add_argument("--duration", type=float, default=20.0)
    parser.add_argument("--warm-up", type=float, default=3.0)
    parser.add_argument("--out", type=Path, default=None)
    options = parser.parse_args(argv)
    conditions = [parse_condition(name.strip()) for name in options.conditions.split(",")]
    if conditions[0].name != "none":
        parser.error("the first condition is the base and must be none")
    out = options.out or Path(tempfile.mkdtemp(prefix="redline-ab-"))
    out.mkdir(parents=True, exist_ok=True)
    rounds = 0
    while True:
        rounds += 1
        print(f"round {rounds}", flush=True)
        # Each round rotates the order, so no condition always runs first after a quiet spell.
        shift = (rounds - 1) % len(conditions)
        for condition in conditions[shift:] + conditions[:shift]:
            run_once(options.godot, condition, options, out / f"{condition.name.replace(':', '-')}-{rounds}.json")
        if rounds < max(options.runs, 2):
            continue
        summary = summarise(conditions)
        narrow = all(entry.get("interval_ms", 0.0) < options.target_ms
                     for entry in summary["conditions"].values())
        if narrow or rounds >= options.max_runs:
            break
    summary["target_ms"] = options.target_ms
    passed, lines = verdict(summary)
    summary["passed"] = passed
    (out / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8", newline="\n")
    print("\n".join(lines))
    print(f"{'PASSED' if passed else 'FAILED'} after {rounds} rounds; reports in {out}")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
