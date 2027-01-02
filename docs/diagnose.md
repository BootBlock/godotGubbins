# Diagnose: the rules that find a problem

Diagnose says what limits your game and recognises common performance problems while it runs. It
has two parts: the [**"Bound by"**](bound_by.md) verdict, which Redline's panel shows on its Overview, and the
**rules engine**, which evaluates rules (text resources you can read, change and add to) over the
game's figures and raises a finding when one fires. Stability: **experimental** (its API may change
before 1.0). The guidance that explains each finding, verifies its fix and builds a prompt from it is
Guide's ([guide.md](guide.md)). [The core rules](core_rules.md) are those that ship, and
[the figures](metrics.md) are what a rule can read.

| Question | Section |
|---|---|
| How do I run it, and what does a finding say? | [The rules engine](#the-rules-engine) |
| How do I write a rule? | [A rule](#a-rule) |
| How do I switch a rule off, or add my own? | [Packs and overrides](#packs-and-overrides) |
| How do I write a trigger? | [The trigger language](#the-trigger-language) |
| What does it cost the game? | [Its cost](#its-cost) |

## The rules engine

A `GubbinsDiagnosis` loads the rules that apply, compiles each trigger once, and, while it is held,
evaluates every rule once a second (a diagnose window) over that window's figures:

```gdscript
var diagnosis := GubbinsDiagnosis.new()
diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void:
	print(finding.get_rule_id(), " costs ", finding.get_cost_ms(), " ms: ", finding.get_evidence()))
diagnosis.acquire() # starts it; release() stops it
```

A finding is **raised** when its rule's trigger has held for the rule's sustain window, and
**resolved** when it has not held for as long; one window the other way breaks a run, so a single
spike neither raises nor resolves one. `finding_raised` and `finding_resolved` hand on the
`GubbinsFinding` (its rule, severity, cost, evidence, the "Bound by" verdict as it was raised, and
when it was raised and resolved), and `get_findings()` lists the standing ones, costliest first.
A standing finding's cost is kept current each evaluation; `costs_changed` is emitted after an
evaluation that changed one, so a view re-ranks only then.
`frame_state_changed` is emitted after an evaluation that gave the frame another state than the last one.
Each finding has a number (`get_number()`) that no other finding of the run gets.
`GubbinsDiagnosis.get_shared()` is the diagnosis that the findings view and Pitwall's tool `performance` use, unless
the game gave them one of its own. Each holds it for itself, so it stops when the last one lets go.

While Guide runs, a resolved finding whose guidance has a verify clause is watched
(`get_verifying()`) until the clause has held for its sustain window, then verified
(`finding_verified`; see [guide.md](guide.md)).

`reload()` reads the rules again. The findings that stand are kept, but a finding whose rule is gone or
turned off is resolved. `get_rule_ids()` lists the rules that run, and `get_skipped_ids()` those that are
off or do not apply here. While a headset's session runs and nobody uses the headset, the diagnosis
neither raises nor resolves a finding ([xr.md](xr.md)).

Held like a probe (`acquire`, `release`), a diagnosis does no work at all until it is held or after
its last holder lets go: no frame signal, no probe, no source shown. There is one exception: after the first hold
of a log figure, each printed message still costs one call and one check. Held, it holds only what its
rules' metrics need (the sampler, the render-time probe, the sources it reads). With the Project
Setting `gubbins/modules/diagnose/enabled` off it cannot be acquired and does nothing.

A test or a tool gives it rules of its own (`rules`, in place of the packs) and figures of its own
(`metrics`, a `GubbinsScriptedMetrics`), then calls `evaluate(now_usec)` with times of its own.

The addon has four scripts for this: `addons/gubbins/tools/find_problems.gd` plays a scene and prints its findings,
`addons/gubbins/tools/watch_memory.gd` says whether the memory of a scene grows and what holds it,
`addons/gubbins/tools/check_rules.gd` says which rules are in use and what is wrong with one, and the autoload
`addons/gubbins/tools/warn.gd` warns in the output when a rule of your own finds a problem in a debug build.

## A rule

A rule is a `GubbinsRule`, a text `.tres`:

| Field | What it is |
|---|---|
| `id` | A stable id, such as `CPU-SCRIPT-001`. A later rule of the same id replaces an earlier one. |
| `version` | The rule's own version, from 1. |
| `title` | Its title, as a translation key. |
| `area` | Its area, such as `cpu`, `gpu`, `memory` or `physics`. |
| `renderers` | `forward_plus`, `mobile`, `gl_compatibility`: the renderers it applies to (none: all). |
| `platforms` | Feature tags (`windows`, `linux`, `android`, `web`, or your own export tags): it applies where one is a feature (none: everywhere). |
| `min_engine`, `max_engine` | The engine versions it applies to, both inclusive (`4.8`, or `4.8.1`; a bound with no patch spans every patch). |
| `trigger` | When it fires: an expression of the trigger language, with an optional `for <duration>`. |
| `severity` | `SEVERITY_INFO`, `SEVERITY_WARNING` (the default) or `SEVERITY_CRITICAL`. |
| `cost` | What a finding costs in milliseconds, its excess over the budget, such as `max(0, gpu - budget.gpu_ms)`. Findings are ranked by it; a finding with no cost ranks last. |
| `evidence` | The metric ids, or expressions such as `slope(orphan_nodes, 5s)`, whose values are captured when it is raised. |
| `guidance_id` | The id of the guidance that explains it ([guide.md](guide.md)). While Guide runs, an id that names no guidance is reported. |
| `enabled` | Whether it runs by default. |

```
[gd_resource type="GubbinsRule" format=3]

[resource]
id = "GPU-EXAMPLE-001"
title = &"The GPU takes longer than its budget"
area = &"gpu"
trigger = "gpu > budget.gpu_ms and bound_by.gpu == 1 for 3s"
cost = "max(0, gpu - budget.gpu_ms)"
evidence = PackedStringArray("gpu", "draw_calls", "primitives")
guidance_id = &"gpu-over-budget"
```

A trigger, a cost or an evidence id with a fault (a syntax error, an unknown metric) fails at load,
never at run time. So does an engine version that cannot be read. The rule is left out, and the
fault is printed as an error and listed by `get_problems()` with the rule's id, the field and the
column, such as `GPU-EXAMPLE-001: trigger, column 7: unknown metric 'gpus'`.

## Packs and overrides

A pack is a folder of rule resources (`.tres` or `.res`), read in the order of their file names
(the loader's own listing, so it works in an exported game). The shipped core pack,
`addons/gubbins/rules/core/`, loads first; then the folders listed in the Project Setting
`gubbins/rules/packs`, in order. A pack folder that does not exist, or a file in one that is not a
`GubbinsRule`, is reported as a problem.

The Project Setting `gubbins/rules/overrides` is a dictionary of rule id to `off`, `on`, `info`,
`warning` or `critical`: it turns a rule off or on, or gives it a severity of your own (which also
turns it on). An override that names no rule, or a value that is none of these, is reported.

## The trigger language

```
gpu > budget.gpu_ms * 0.9 and draw_calls >= 3000 for 2s
```

Loosest binding first: `or`; `and`; `not`; one comparison (`<`, `<=`, `>`, `>=`, `==`, `!=`;
comparisons do not chain, so `a < b < c` is a fault: join them with `and`); `+` and `-`; `*` and `/`;
unary `-`; then a number, a metric id, a function call or a parenthesised expression. Binary
operators associate to the left (`2 - 3 - 4` is -5). `not` binds looser than a comparison and
tighter than `and`: `not a > b` is `not (a > b)`.

- **Numbers** may carry a unit straight after them: `ms` and `s` are times in milliseconds (`2s` is
  2000), and `KiB`, `MiB` and `GiB` are bytes. `KB`, `MB` and `GB` are refused as ambiguous.
- **Booleans** are 1 and 0; a number is true unless it is 0.
- **Unmeasured figures.** A metric not measured (a GPU time where no view is measured, a source not
  sampled yet) is unknown. Arithmetic on it is unknown; a comparison with it is unknown, never true;
  `not` unknown is unknown; `a and b` is false if either is false, `a or b` true if either is true,
  and unknown otherwise. A trigger fires only when it is true, so an unmeasured figure never fires a
  rule, however the rule negates it.
- **`for <duration>`** ends a trigger: the trigger must hold for that long (in whole diagnose
  windows: `for 2s` is two windows in a row) before the finding is raised, and lapse for as long
  before it resolves. Without it, one window raises and one resolves.
- **Functions:** `slope(expr, <duration>)` is the change of `expr` a second over the last
  `duration` (a least-squares fit of its value at each evaluation; unknown until the window is full
  or while an unmeasured value is in it), for leaks: `slope(orphan_nodes, 30s) > 1 for 10s`.
  `min(a, b)` and `max(a, b)` are the lesser and the greater. `changed(expr)` is true in the evaluation
  that finds another value than the last known one.

## Its cost

Measured on 31 December 2026 with a release build in Godot's release template, on a desktop that was busy with other
work (Windows, 32 logical processors), in the bench scene with a cap of 120 frames a second. Held, the diagnosis and all that
it holds took 0.065 ms of the main thread in a frame (95 % interval 0.044 to 0.19 ms, six pairs of runs), and 0.3 MiB of
memory after 8 seconds. Its start took 16 to 26 ms, because it reads the files of the rules and the guidance. Pitwall
reads these files on other threads first, and its start then took 4 to 6 ms. To measure it yourself, run
`tools/redline_ab.py` with `--conditions none,diagnosis`.

Unheld it does nothing, except for the
one call and one check for each printed message after the first hold of a log figure. Held,
it runs on the scene tree's process frame, and each frame it reads the clock, checks that its module
runs and that its rules are current (two flags and a comparison of the catalogue's revision), and
asks two rate clocks whether they are due. Four times a second it polls the sources its rules read,
reads the figures that are meaned over the window and samples "Bound by" where a rule reads it; once
a second it reads every metric and runs each rule's compiled program over the window's values
without allocating. What it holds costs on its own: the sampler, where a rule reads a part of the
frame, records every frame (four signal hooks); the main view's render-time measurement, where a
rule reads the GPU, times every frame it draws; and the census, held only while a rule reads one of
its counts, walks the tree at 0.5 Hz, at most 512 nodes a frame (above). The search for idle log
functions, held only while a rule reads its figure, walks the tree at 0.2 Hz in the same way.
