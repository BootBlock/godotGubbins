# Diagnose: "Bound by" and the rules engine

Diagnose says what limits your game and recognises common performance problems while it runs. It
has two parts: the **"Bound by"** verdict, which Redline's panel shows on its Overview, and the
**rules engine**, which evaluates rules (text resources you can read, change and add to) over the
game's figures and raises a finding when one fires. Stability: **experimental** (its API may change
before 1.0). The guidance that explains each finding, and the prompts built from it, come later.

## "Bound by"

"Bound by" judges what holds the frame rate back, over a window of 2.5 seconds, so the text holds
still long enough to read. It is fed four times a second with the mean of the frames since the last
sample (the frame and its physics, process and draw), the GPU's time of the main view, and the value
of each host row (below). The rules, first match wins:

1. Nothing measured yet: "Measuring".
2. The mean frame is within 5 % of the cap's interval (the frame cap or vertical sync, from the
   host's `frame_cap_ms`): **held by** the cap ("Held by VSync at 144 FPS"), whatever else is busy.
3. The mean frame is over the frame budget (the host's `budget("frame_ms", tier)`) and the host
   reports a shortfall (`memory_pressure`): **memory** ("Memory: 0.6 GB available"), or failing that
   **video memory** ("Video memory 93% full").
4. The GPU was measured and its mean is at least 85 % of the frame: **GPU** ("GPU: 14.0 of
   16.7 ms").
5. Physics, process and draw together are under 60 % of the frame: **waiting** on something outside
   the game, such as the machine's load or the display's pacing ("Waiting: work 9.0 of 35.9 ms").
6. Otherwise the largest part (physics, then draw, then process on a tie): **physics**, **CPU
   rendering** or **game logic**, unless a host row spent inside that part has a mean of at least
   half of it, when the verdict names that row ("Streaming: 6.0 of 20.0 ms").

**Host rows.** A `GubbinsRowSpec` of a registered source can say which part of the frame its
milliseconds are spent inside (`frame_part`: physics, process or draw). A game whose world streamer
runs inside the process step declares its streamer's time that way, and "Bound by" then tells
streaming apart from the rest of the game's logic. Every text passes the host's `translate`.

**The seam.** The frame budget, the cap and the memory pressure are the host's (`GubbinsHost`), so
a game keeps its own rules: `_budget`, `_frame_cap_ms`, `_frame_cap_name` (what the cap is called;
by default "VSync" or "the frame cap") and `_memory_pressure`, whose dictionary gives
`system_shortfall` and `video_shortfall` in bytes and may give the figures the text shows:
`available_bytes` (else the machine's own reading), `video_used_bytes` and `video_bytes`. The
default host reports no shortfall, so it never says memory.

**In the panel.** The figure `bound_by` is a text row, shown first on the shipped Overview. It holds
the sampler and the main view's render-time probe only while it is shown, and a span the panel was
hidden for never counts. **For a script**, `GubbinsBoundBy` judges figures you feed it (a benchmark,
a fly-through, a test of your host) with the same rules and text.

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
`GubbinsFinding` (its rule, severity, cost, evidence, and when it was raised and resolved), and
`get_findings()` lists the standing ones, costliest first.

Held like a probe (`acquire`, `release`), a diagnosis does no work at all until it is held or after
its last holder lets go: no frame signal, no probe, no source shown. Held, it holds only what its
rules' metrics need (the sampler, the render-time probe, the sources it reads). With the Project
Setting `gubbins/modules/diagnose/enabled` off it cannot be acquired and does nothing.

A test or a tool gives it rules of its own (`rules`, in place of the packs) and figures of its own
(`metrics`, a `GubbinsScriptedMetrics`), then calls `evaluate(now_usec)` with times of its own.

### A rule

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
| `evidence` | The metric ids whose values are captured when it is raised. |
| `guidance_id` | The id of the guidance that explains it (the guidance itself comes later). |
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
never at run time: the rule is left out, and the fault is printed as an error and listed by
`get_problems()` with the rule's id, the field and the column, such as
`GPU-EXAMPLE-001: trigger, column 7: unknown metric 'gpus'`.

### Packs and overrides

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
  `min(a, b)` and `max(a, b)` are the lesser and the greater.

### Metrics

A metric id is any figure id of the figure catalogue (`GubbinsFigures.get_ids()` lists them; the
panel and the rules read the one catalogue):

| Family | Ids | Read as |
|---|---|---|
| Parts of the frame | `frame`, `work`, `physics`, `process`, `draw` with `.mean` or `.last` | The mean over the diagnose window of every frame timed in it, never one frame's. |
| Their statistics | the same parts with `.worst`, `.p50`, `.p95`, `.p99`, `.low_1`, `.low_01` | Over the last 1,200 frames, at the window's end. |
| Frame rate | `fps` | From the window's mean frame. |
| Render times | `gpu`, `render_cpu` | The main view's measured times, sampled four times a second and meaned over the window (unmeasured where the view is not measured). |
| Engine counters | `draw_calls`, `primitives`, `objects_drawn`, `objects`, `resources`, `nodes`, `orphan_nodes`, `static_memory`, `video_memory`, `texture_memory`, `buffer_memory`, `streaming_texture_memory`, `physics_3d_active`, `physics_3d_pairs`, `physics_3d_islands`, `physics_2d_active`, `physics_2d_pairs`, `physics_2d_islands`, `navigation_maps`, `navigation_agents`, `navigation_polygons`, `audio_latency` | At the window's end. |
| Pipeline compilations | `compiles_canvas`, `compiles_mesh`, `compiles_surface`, `compiles_draw`, `compiles_specialisation` | Counts since the game started, at the window's end (`slope` gives a rate). |
| Machine memory | `machine_in_use`, `machine_available` | In bytes, read once a second on a worker thread. |
| Engine settings | `physics_interpolation` (1 or 0), `physics_ticks`, `max_physics_steps`, `max_fps`, `vsync` (1 or 0), `frame_cap` (ms) | At the window's end. |
| "Bound by" | `bound_by.<cause>`: `none`, `capped`, `gpu`, `memory`, `video_memory`, `physics`, `process`, `draw`, `waiting`, `host` | 1 while the last verdict is that cause, else 0; unmeasured before the first verdict. |
| Budgets | `budget.<figure>`, such as `budget.frame_ms`, `budget.gpu_ms`, `budget.draw_calls` | The host's budget at the tier in force (read again when the host changes). |
| Your sources | `<source key>/<row>` | A millisecond row is sampled at its rate and meaned over the window; any other row is its last value. |
| Your custom monitors | the monitor's name, such as `game/enemies` | `Performance.get_custom_monitor` at the window's end (a time monitor in milliseconds). A name with a character outside letters, digits, `_`, `.` and `/` cannot be named in a trigger. |

## Its cost

What Diagnose costs a game is **not yet measured** for this version. Unheld it does nothing; held,
each frame costs a clock comparison, four samples a second read the figures that need them, and an
evaluation once a second runs each rule's compiled program over the window's values without
allocating.
