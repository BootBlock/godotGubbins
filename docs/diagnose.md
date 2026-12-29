# Diagnose: "Bound by" and the rules engine

Diagnose says what limits your game and recognises common performance problems while it runs. It
has two parts: the **"Bound by"** verdict, which Redline's panel shows on its Overview, and the
**rules engine**, which evaluates rules (text resources you can read, change and add to) over the
game's figures and raises a finding when one fires. Stability: **experimental** (its API may change
before 1.0). The guidance that explains each finding, verifies its fix and builds a prompt from it is
Guide's ([guide.md](guide.md)).

## "Bound by"

"Bound by" judges what holds the frame rate back, over a window of 2.5 seconds, so the text holds
still long enough to read. It is fed four times a second with the mean of the frames since the last
sample (the frame and its physics, process and draw), the GPU's time of the main view, and the value
of each host row (below). The rules, first match wins:

1. Nothing measured yet: "Measuring".
2. The mean frame is no more than 5 % over the cap's interval (the frame cap, vertical sync or a
   headset's refresh, from the host's `frame_cap_ms`): **held by** the cap ("Held by VSync at 144 FPS"),
   whatever else is busy.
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
by default "VSync", "the headset" or "the frame cap") and `_memory_pressure`, whose dictionary gives
`system_shortfall` and `video_shortfall` in bytes and may give the figures the text shows:
`available_bytes` (else the machine's own reading), `video_used_bytes` and `video_bytes`. The
default host reports no shortfall, so it never says memory.

**In the panel.** The figure `bound_by` is a text row, the first figure of the shipped Overview,
under its Timing heading. It holds the sampler and the main view's render-time probe only while it
is shown, and a span the panel was hidden for never counts. **For a script**, `GubbinsBoundBy`
judges figures you feed it (a benchmark, a fly-through, a test of your host) with the same rules and
text.

**Part of Diagnose.** "Bound by" is Diagnose's: its figures (`bound_by` and `bound_by.<cause>`) are a
family the module adds to the figure catalogue as it starts. Redline needs only the core, so with
Diagnose switched off (`gubbins/modules/diagnose/enabled`) or not built (`GUBBINS_MODULE_DIAGNOSE=OFF`)
the panel loads the shipped Overview without the row, quietly, and holds nothing for it: the
catalogue knows the ids as Diagnose's (`GubbinsFigures.get_missing_module("bound_by")` is
`diagnose`), so a layout or a pin that names one leaves it out, while an id no one knows is still
shown as such.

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

A metric id is any figure id of the figure catalogue that is one number (`GubbinsFigures.get_ids()`
lists them; the panel and the rules read the one catalogue). A heading, a graph, a table and the
text `bound_by` are not metrics. Write an id in quotes where it has a character other than letters,
digits, `_`, `.` and `/`: `'gpu_renderer_pass.Render Shadows.p95' > 3`. Single and double quotes do
the same. An id that has one of them goes in the other. The `evidence` list takes ids without
quotes.

| Family | Ids | Read as |
|---|---|---|
| Parts of the frame | `frame`, `work`, `physics`, `process`, `draw` with `.mean` or `.last` | The mean over the diagnose window of every frame timed in it, never one frame's. |
| Their statistics | the same parts with `.worst`, `.p50`, `.p95`, `.p99`, `.low_1`, `.low_01` | Over the last 1,200 frames, at the window's end. |
| Frame rate | `fps` | From the window's mean frame. |
| Render times | `gpu`, `render_cpu` | The main view's measured times, sampled four times a second and meaned over the window (unmeasured until the view's measurement has a reading: the engine reads 0 before, as it does headless). |
| Engine counters | `draw_calls`, `primitives`, `objects_drawn`, `objects`, `resources`, `nodes`, `orphan_nodes`, `static_memory`, `video_memory`, `texture_memory`, `buffer_memory`, `streaming_texture_memory`, `physics_3d_active`, `physics_3d_pairs`, `physics_3d_islands`, `physics_2d_active`, `physics_2d_pairs`, `physics_2d_islands`, `navigation_maps`, `navigation_agents`, `navigation_polygons`, `audio_latency` | At the window's end. |
| Pipeline compilations | `compiles_canvas`, `compiles_mesh`, `compiles_surface`, `compiles_draw`, `compiles_specialisation` | Counts since the game started, at the window's end (`slope` gives a rate). |
| Machine memory | `machine_in_use`, `machine_available` | In bytes, read once a second on a worker thread. |
| Counters, while it runs | `counter.process_cpu`, `counter.machine_cpu`, `counter.process_private`, `counter.process_resident`, `counter.gpu_load`, `counter.video_memory_used`, `counter.video_memory_budget`, `counter.video_memory_total` | Read once a second on a worker thread while a rule holds one; unknown where the platform gives none ([counters.md](counters.md)). |
| GPU passes, while it runs | `gpu_pass.<path>` and `gpu_renderer_pass.<path>`, with `.median`, `.p95`, `.p99`, `.worst` or `.share` | The GPU time of a pass over the last 1,200 frames; unknown where the pass did not run or the renderer has no rendering device ([gpu_passes.md](gpu_passes.md)). |
| Engine settings | `physics_interpolation` (1 or 0), `physics_ticks`, `max_physics_steps`, `max_fps`, `vsync` (1 or 0), `frame_cap` (ms) | At the window's end. |
| The census of the tree | `nodes_processing`, `nodes_physics_processing`, `shadow_lights`, `voxel_gi` | The counts of the last whole walk of the tree (below); unmeasured until the first walk ends. |
| Render passes | `visible_draw_calls`, `visible_primitives`, `shadow_draw_calls`, `shadow_primitives` | The main view's last frame, by pass (`RenderingServer.viewport_get_render_info`), at the window's end. |
| The main view's settings | `sdfgi`, `volumetric_fog`, `ssil` (1 or 0), `render_pixels`, `gpu_integrated` (1 or 0) | At the window's end (below). |
| "Bound by" | `bound_by.<cause>`: `none`, `capped`, `gpu`, `memory`, `video_memory`, `physics`, `process`, `draw`, `waiting`, `host` | 1 while the last verdict is that cause, else 0; unmeasured before the first verdict. Diagnose's own family (above). |
| Cost scopes | `scope.<name>`, and with `.own`, `.calls`, `.unseen`, `.unchanged`, `.elements` or `.scaling` | The scope's time a frame in milliseconds, every thread together; its own time on the main thread; its calls a frame; and what its notes say of those calls: over the last 1,200 frames recorded (`.scaling`: over its last 1,200 calls that gave their elements), at the window's end. Reading one holds the scopes' recording; unmeasured before a frame is recorded. Capture's family ([capture.md](capture.md#scope-and-hitch-figures)). |
| Hitches | `hitches` | The hitches the hitch recorder recorded in the last 60 seconds, at the window's end; unmeasured while no Redline panel or overlay holds the recorder (reading it holds nothing). Capture's family. |
| Log messages | `log.per_frame`, `log.per_second` | The messages that the game printed in the last whole second, at the window's end; unmeasured before the first (below). Diagnose's own family. |
| Idle log functions | `log.idle_hooks` | The `_process` and `_physics_process` functions that only print and that run while their switch is off, counted for each node, from the last whole walk of the tree (below). Unmeasured until the first walk ends. Diagnose's own family. |
| A headset, while its module runs | `xr.wait`, `xr.render_submit`, `xr.period`, `xr.refresh`, `xr.interval`, `xr.lead`, `xr.late_frames`, `xr.late_refreshes`, `xr.should_render` | At the window's end ([xr.md](xr.md)). |
| Budgets | `budget.<figure>`, such as `budget.frame_ms`, `budget.gpu_ms`, `budget.draw_calls` | The host's budget at the tier in force (read again when the host changes), written as the figure it budgets is (`budget.draw_calls` as a count, 2,000). |
| Your sources | `<source key>/<row>` | A millisecond row is sampled at its rate and meaned over the window; any other row is its last value. |
| Your custom monitors | the monitor's name, such as `game/enemies` | `Performance.get_custom_monitor` at the window's end (a time monitor in milliseconds). |

**The census of the tree.** No engine monitor counts the nodes that process, so a census walks the
whole tree, every node with its internal children, once every two seconds (the walk rate, 0.5 Hz),
only while a diagnosis or a board that reads one of its counts holds it (`GubbinsProbes`
`acquire_census`); unheld it does no work at all. Its cost is a walk: a few engine calls a node, so
linear in the nodes in the tree. A walk visits at most 512 nodes a frame, so a large tree spreads it
over frames and no frame pays the whole walk, and its counts are published when it ends. A node
added, removed or moved during a walk may be counted or missed by that walk, never twice: the walk
keeps the ids it has visited (in a set it reuses, so it allocates only when the tree outgrows every
walk before), and passes over a node taken out of the tree with its subtree. It counts:

- `nodes_processing`: the nodes whose process or physics process is on and that can process now
  (not disabled, not paused); `nodes_physics_processing`, those whose physics process is on.
- `shadow_lights`: the `Light3D` nodes visible in the tree with their shadow on, of any kind.
- `voxel_gi`: the `VoxelGI` volumes visible in the tree.

`GubbinsCensus.walk_now()` takes a whole walk at once, for a tool or a check.

**Log messages.** While a rule or a board reads `log.per_frame` or `log.per_second`, Diagnose hears each message
that the engine prints, on the thread that prints it, and counts it. Errors, warnings and the output
of `printerr` do not count: a game must report those. For a sample of the messages, about four in a
tenth of a second at 30 messages in that time, it also reads which script line printed them. A
finding that rests on these figures names up to eight of those lines, each with its share of the
messages of the last 10 to 20 seconds (`GubbinsFinding.get_places()`). The share is an estimate.
Diagnose adds its logger to the engine when the first reader holds a log figure. The logger then
stays until the game ends, because the engine cannot safely remove one while another thread prints.
With no reader, a message costs one call and one check. It does not see files that a script writes
itself (`FileAccess`), nor a timer or a thread that exists only for a diagnostic.

**Idle log functions.** A check such as `if trace:` in `_process` stops the output, but the engine
still calls the function on each node. `log.idle_hooks` counts those calls. While a rule or a board
reads it, Diagnose walks the tree once every five seconds. A walk visits at most 512 nodes a frame.
Diagnose looks only at the nodes that process, and only at GDScript. It reads the source of each of
their scripts once, and again only when the source changes. In a frame that reads a script, each 64
characters of the source count as one node. To compare a source with the one read before, 1,024
characters count as one. One long script is still read whole in one frame.

A function counts only where its source proves that it does nothing now:

- It has one check, `if trace:` around the calls that print, or `if not trace: return` before them.
- Everything else in it is `print`, `print_rich`, `print_verbose` or another function that prints.
  `push_error`, `push_warning` and `printerr` are not diagnostics.
- The switch is a variable of the same script, with no `set` and no `get`, so reading it runs no code.
- The switch now has the value with which the function prints nothing.

All other functions are left out, also one that asks an autoload or a constant for its switch. The
figure is thus a lowest count. A finding that rests on it names up to eight functions, each with its
script line, its switch and its number of nodes. Where no script has its source, as in an exported
game, the figure is unmeasured.

**The main view's settings.** `sdfgi`, `volumetric_fog` and `ssil` read the environment the main
view draws with: its current camera's own environment, else its world's, else the world's fallback;
a view with none (a 2D game) reads 0. `render_pixels` is the main view's size scaled by its 3D
resolution scale, in each direction. `gpu_integrated` is 1 where the graphics adapter says it is
integrated, 0 where it is discrete, virtual or the processor, and unmeasured where it says neither
(as headless). The engine gives no reading of the video memory's size; Counters'
`counter.video_memory_total` gives the adapter's, where the platform does, to tell a small card from
a large one.

## The core pack

The shipped core pack, `addons/gubbins/rules/core/`, covers the twelve most common performance
problems. Each rule's time thresholds are the host's budgets (`budget.<figure>`, the shipped
`addons/gubbins/budgets/default.tres` aims at 60 frames a second), so a game that sets its own
budgets sets its own thresholds; a rule whose budget the host does not give stays quiet. Each
waits for its sustain window before it is raised, so a hitch never raises one: three windows,
two for `GPU-COMPILE-001`, five for `CPU-LOG-001`, six for `CPU-LOG-002` and twenty for the leak rule.

| Id | Fires when | Why that threshold | Cost |
|---|---|---|---|
| `CPU-SCRIPT-001` | `process.mean > budget.process_ms for 3s` | The process step (scripts and nodes) over its budget, 4 ms of a 16.7 ms frame by default, the share left once physics, the CPU's half of rendering and the GPU's wait are paid. | The excess over the budget. |
| `CPU-NODES-001` | `nodes_processing > budget.nodes_processing for 3s` | Each process call costs its dispatch however little it does; Godot's own advice is to turn processing off where it is not needed. The budget (1,000 nodes) is the suite's chosen default, not a figure from Godot's documentation. | A proxy, assumed and not measured: a microsecond a node past the budget (`* 0.001` ms), a guess at a call's dispatch that ranks the finding below a measured excess of a millisecond or more. The real cost a call is to be measured in the deferred measurement block. |
| `GPU-COMPILE-001` | `slope(compiles_draw, 1s) > 0 for 2s` | A pipeline compiled as a frame draws stalls that frame (the first sight of a material or a pass); since Godot 4.4 the ubershaders should leave none, so compiles in two windows in a row are a run of first-sight hitches. Forward+ and Mobile. | The worst frame's excess over the frame budget. |
| `CPU-DRAWCALLS-001` | `draw_calls > budget.draw_calls and draw.mean > budget.draw_ms and bound_by.gpu == 0 for 3s` | Many draw calls cost the CPU's half of rendering. The budget (2,000) is the suite's chosen default for a desktop at 60 frames a second, not a figure from Godot's documentation: a starting point a game replaces with its own. It fires only when the draw step is also over its time budget and the GPU is not what holds the frame, so the count alone never fires it. | The draw step's excess over its budget. |
| `GPU-SHADOW-001` | `gpu > budget.gpu_ms and shadow_primitives >= visible_primitives for 3s` | A shadowed omni light draws the scene up to six times and a directional light up to four; when the shadow passes draw at least as much as the camera sees, shadows are at least half of the geometry the GPU draws. | The GPU's excess over its budget, times the shadow passes' share of the primitives. |
| `GPU-FILL-001` | `gpu > budget.gpu_ms and primitives < budget.primitives / 4 and draw_calls < budget.draw_calls / 4` and no GI or volumetric effect on, `for 3s` | The GPU over its budget while the geometry is under a quarter of its budgets: the time goes on pixels, overdraw, transparency, costly shaders or the resolution. It is a proxy: the engine gives no per-pass GPU time, so it cannot tell overdraw from a costly shader or a high resolution, nor see a fill cost hidden under heavy geometry. | The GPU's excess over its budget. |
| `GPU-GI-001` | `gpu > budget.gpu_ms and (sdfgi == 1 or volumetric_fog == 1 or ssil == 1 or voxel_gi > 0) for 3s` | SDFGI, VoxelGI, SSIL and volumetric fog are Forward+'s costliest effects, which Godot's documentation advises against on low-end and integrated GPUs; weak hardware is hardware whose GPU misses its budget with them on. Forward+ only. | The GPU's excess over its budget. |
| `PHYS-JITTER-001` | `physics_interpolation == 0`, a body awake or a node physics processing, and the frame cap (`frame_cap`) more than 0.5 ms from the physics step's interval, `for 3s` | Without interpolation a body is drawn where the last physics step left it, so where the frame rate is not the physics rate (uncapped, a different cap or display rate) motion stutters; Godot's documentation recommends interpolation. It cannot see whether the bodies are on screen, nor a cap that is a whole multiple of the physics rate. | 0: it costs no frame time, so it ranks below every finding that does. |
| `PHYS-COST-001` | `physics.mean > budget.physics_ms for 3s` | The physics steps over their budget, 4 ms by default; past it, a slow step can make the next frame run more steps and fall further behind. | The excess over the budget. |
| `MEM-LEAK-001` | `slope(orphan_nodes, 5s) > 0.5 or slope(resources, 5s) > 0.5 or slope(objects, 5s) > 10 for 20s` | Godot's documentation names a rising orphan node count a leak. A rise each five seconds held for twenty: a load or a pool filled once is a step, which holds for at most five windows, and a spike for at most three, so neither fires it. It sees leaks of about one node or resource every two seconds or faster (ten objects a second); a slower leak is missed. Critical. | 0: it costs no frame time yet. |
| `CPU-LOG-001` | `log.per_second > 20 for 5s` | A message a frame at 30 frames a second, or a message a physics step at 30 steps a second, is 30 messages a second: the threshold is two thirds of that. Messages about events come at this rate only in bursts, and the five seconds leave those out. Errors and warnings do not count. | 0: the engine gives no time for a message, so it ranks below every finding with a measured cost. |
| `CPU-LOG-002` | `log.idle_hooks > 0 for 6s` | A function that only prints and whose switch is off does nothing, so one is one too many. The tree is walked every five seconds, so six windows need two walks that agree. It is a hint (`SEVERITY_INFO`), since a few such calls cost little. | The proxy of `CPU-NODES-001`, assumed and not measured: a microsecond a call. |

Each rule names the guidance that explains it (`guide.cpu.script`, `guide.cpu.nodes_processing`,
`guide.gpu.pipeline_compiles`, `guide.cpu.draw_calls`, `guide.gpu.shadows`, `guide.gpu.overdraw`,
`guide.gpu.global_illumination`, `guide.physics.jitter`, `guide.physics.cost`,
`guide.memory.leaks`, `guide.cpu.log`, `guide.cpu.idle_log`), shipped in Guide's core guidance pack ([guide.md](guide.md)).

### The proofs

Every rule is proven on **fed figures** (`project/tests/check_core_rules.gd`, in CI): figures that
model its cause raise it exactly when its sustain window has held, with the cost its table gives;
the clean figures keep it quiet; a single window's spike does not raise it; and it resolves once its
cause goes. Each also has a **real scene** (`project/diagnose/`, listed in `proofs.gd`) that causes
it, a modest cause, and a clean scene that causes none. Every scene, headless or windowed, runs for
the same **proof horizon** (`proofs.gd`, `HORIZON_WINDOWS`, 28 diagnose windows): past the last window at
which any core rule can first be raised (the leak rule's, window 25), so a scene that must fire its
rule and nothing else, or the clean scene that must fire nothing, is watched long enough for every
rule to show a false fire. A scene whose rule reads a count or a rate is sized from the rule's
threshold, one whose rule reads a time or the GPU is a chosen cause. Five of the scene proofs run
now, headless, in CI; the other seven are written but **not yet run**: they need a window and a
real GPU, and run in the deferred measurement block.

- The rules that read only counts and settings (`CPU-NODES-001`, `PHYS-JITTER-001`,
  `MEM-LEAK-001`, `CPU-LOG-001`, `CPU-LOG-002`) run on their scenes headless in CI (`project/tests/check_diagnose_scenes.gd`):
  each scene, and the clean scene, runs for the proof horizon under a diagnosis of these five rules
  alone, and must fire its rule and no other of the five; the clean scene none.
- The rules that read times or the GPU run windowed, on a real GPU, one process at a time, as part
  of a release's measurement block (never on a shared runner):

  ```
  godot --path project --script res://diagnose/run_proofs.gd [-- --only=<scene>]
  ```

  It runs each scene, and the clean scene, for the proof horizon under a live diagnosis of the core
  pack, with the host's budgets the proof budgets (`project/diagnose/proof_budgets.tres`: the
  shipped budgets with the GPU's and each part's time budget halved or lower, and the frame budget
  kept at 16.67 ms, which "Bound by" judges against), prints the rules each scene fired, then checks on the
  shadows scene that each render pass figure reads its own pass (headless every pass reads 0). It
  exits 0 when every scene fired its rules and nothing else, the clean scene fired none and every
  pass figure read its pass; 1 on a miss, a false fire, a figure read from another pass, or a core
  rule that did not load. With `--only`, it runs that one scene and leaves out the check of the render
  passes.

## Its cost

What Diagnose costs a game is **not yet measured** for this version. Unheld it does nothing, except for the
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
