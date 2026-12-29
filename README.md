# godotGubbins

A native optimisation suite for Godot 4.8. It measures your game while it runs, shows what limits
the frame rate and why, tells you what to check first and how to fix it, and hands the finding to a
coding agent as a ready-made prompt, with the evidence to back it.

![Redline's panel, the findings view and the overlay over the sample project's broken scene](docs/images/redline-and-findings.png)

> **Status: early development.** Redline, Diagnose, Guide, Capture, Counters, GPU passes, Benchmark,
> the advisor and Pitwall are built and experimental: their APIs may change before 1.0. XR is in
> development and has not yet run with a headset. There is no packaged release yet; build it from
> source (below). What each module costs a game is not yet measured for this version. Each module's
> page will give the figures once they are.

## Contents

- [What it does](#what-it-does)
- [Finding a performance problem with it](#finding-a-performance-problem-with-it)
- [Working with a coding agent](#working-with-a-coding-agent)
- [Example prompts](#example-prompts)
- [Quick start](#quick-start)
- [What is planned](#what-is-planned)
- [Platforms](#platforms)
- [Documentation](#documentation)
- [Known issues](#known-issues)
- [Feedback](#feedback)
- [Licence](#licence)

## What it does

The suite is one GDExtension library written in C++, in modules you can switch off at build time or
with a Project Setting (`gubbins/modules/<name>/enabled`). Everything it shows is drawn natively,
and a hidden board, view or recorder does no work at all.

| Module | What it gives you | Page |
|---|---|---|
| **Redline** | A live performance panel of tabs, figures and graphs, and a compact overlay of the figures you pin. Frame time with spikes against your budget, 1 % and 0.1 % lows, percentiles, engine counters, memory, a table of the GPU passes that take the most time, your own figures and the project's `Performance` custom monitors, and the panel's own cost a frame. Layouts, pins, budgets and palettes are resources. | [docs/redline.md](docs/redline.md) |
| **Diagnose** | A "Bound by" verdict, and a rules engine whose core rule pack recognises the twelve most common performance problems, ranks the findings by what they cost, and raises and resolves them over sustain windows. | [docs/diagnose.md](docs/diagnose.md) |
| **Guide** | Guidance for each finding, a findings view, verified fixes, **Copy prompt for an agent** with a preview, a redactor, and an evidence bundle. | [docs/guide.md](docs/guide.md) |
| **Capture** | Cost scopes for your own code (GDScript, C# and C++), captures of every frame on every thread, a hitch recorder, and export as CSV, JSON and a Chrome trace that opens in Perfetto. | [docs/capture.md](docs/capture.md) |
| **Counters** | What the engine does not measure: the game's processor use and memory, the whole machine's processor use, the GPU's load, and video memory used, budgeted and in total. A worker thread reads them once a second, and only while a board or a rule needs them. | [docs/counters.md](docs/counters.md) |
| **GPU passes** | The GPU time of each pass that your game marks and of each of the renderer's own: live figures for boards and rules, a recorded run of a fixed number of frames, and tracks in a capture's trace. | [docs/gpu_passes.md](docs/gpu_passes.md) |
| **Benchmark** | A fixed piece of work measured the same way each time, from the command line: limits for any figure, an exit code for a build server, named baselines, and a before-and-after report that says whether a change is beyond the noise. | [docs/benchmark.md](docs/benchmark.md) |
| **Advisor** | Which rewrite the hot path behind a finding needs, or that none fits, with its evidence and a step-by-step prompt for a coding agent. | [docs/advisor.md](docs/advisor.md) |
| **Pitwall** | A server for coding agents (Model Context Protocol). An agent starts your game, reads its errors with stack traces, looks at the nodes and their live values, records how a value moves and when it leaves its range, finds the first step at which two runs differ, steps time, presses keys, clicks, drags, touches, uses a gamepad and takes pictures. It changes no file, and a release build of your game has no link to it. | [docs/pitwall.md](docs/pitwall.md) |
| **XR** (in development) | A headset's frames as the game and its OpenXR runtime time them: the wait, the submission, the late frames, and the headset's refresh as the frame's budget. Off unless the project turns it on. Not yet run with a headset. | [docs/xr.md](docs/xr.md) |

A figure that the suite cannot read is never shown as 0 or guessed. Counters, GPU passes and XR also
say why it is not known.

The suite's controls have a default theme, used where the game gives them none. It is painted from the
palette in force: dark by default, with a light and a high-contrast palette, or a palette of your own.
See [docs/theme.md](docs/theme.md).

Rules, guidance, prompt templates, layouts, budgets and themes are data. A project adds its own
packs, and overrides a shipped rule by its id.

## Finding a performance problem with it

### 1. See what limits the frame rate

With Diagnose on, Redline's Overview shows a "Bound by" verdict, judged over 2.5 seconds so it holds
still long enough to read: held by the frame cap or VSync, the GPU, CPU rendering, game logic,
physics, memory or video memory, waiting on something outside the game, or a cause of your own (a
host figure spent inside a part of the frame, such as "Streaming: 6.0 of 20.0 ms").

### 2. Let the rules find the problem

Each rule is a text resource with a trigger in a small language over the game's figures, such as
`nodes_processing > budget.nodes_processing for 3s`. Triggers are compiled once and evaluated once a
second. The core pack covers:

- a script-heavy frame;
- too many nodes processing every frame;
- pipelines that compile the first time something is drawn, and the hitches they cause;
- too many draw calls;
- shadow cost;
- overdraw;
- global illumination and volumetrics on weak hardware;
- physics jitter without physics interpolation;
- physics cost;
- leaks (orphan nodes, objects and resources that keep growing);
- a log that never stops: messages written many times a second in normal play;
- log functions that run while their switch is off: a `_process` that only prints still costs its call.

A finding that costs frame time states how much it costs against your budget. The findings view lists
the standing findings first, with the costliest at the top.

### 3. Read what to do about it

Select a finding to see what it means, its likely causes, what to check first, the fixes with their
trade-offs, links to Godot's own documentation, and how the fix is verified. After a fix, the
finding resolves, and it is marked **verified** once the guidance's verify clause has held for its
window.

![A finding's guidance in the findings view](docs/images/theme-findings.png)

### 4. Catch hitches as they happen

While Redline is open and Capture is on, the hitch recorder keeps the frames before and after each spike, with their
cost scopes, counters, pipeline compiles and scene, and marks the spike on Redline's graphs. The
tooltip over a mark shows the frame time against the median, the largest part of the frame and the
costliest scope. The recorder starts to judge after 120 frames.

### 5. Time your own code

Wrap a system in a cost scope (`GubbinsScope.begin(&"ai")` and `end()`, from GDScript, C# or C++;
other GDExtensions can use a header-only helper). While nothing is recording, a scope costs one
branch beyond the engine's call into it. A layout, a pin or
a rule reads its time a frame as `scope.<name>`, and its calls a frame as `scope.<name>.calls`.

### 6. See which GPU pass is slow

The GPU tab lists the passes that take the most GPU time, each with its mean, its 95th percentile and
its share. Mark a pass of your own with two timestamps, and it appears beside the renderer's, which the
engine marks only while it profiles the GPU. A rule can read a pass as `gpu_pass.<path>`. The times
have not yet been compared with the engine's own table on a real GPU.

### 7. Ask which rewrite the hot path needs

While the findings view is shown, the advisor measures the cost scopes behind a processor or physics
finding and reads the GDScript that they time. It puts the cheapest changes first: do less work, then
fix the script. Only then does it weigh C++, worker threads, and a compute, vertex or fragment shader.
It says how sure it is and why it did not choose the others. It states no gain that is not measured,
and none is measured yet.

### 8. Prove the gain

Write a `GubbinsBenchmark` resource that says what runs, for how many frames, and the most that a figure
may be. Save a baseline, make the change, and compare:

```
godot --headless --path <project> --script res://addons/gubbins/benchmark/run.gd -- --benchmark=<file> --save-baseline=before
godot --headless --path <project> --script res://addons/gubbins/benchmark/run.gd -- --benchmark=<file> --baseline=before
```

The report is a Markdown table and JSON. A result that is not certain is never a pass. A headless run
gives the processor's figures only; GPU figures need a window.

### 9. Open it in other tools

Export a capture or a hitch as CSV with PresentMon-style columns, as JSON, or as a Chrome trace that
opens in [Perfetto](https://ui.perfetto.dev/): the frames and their parts on one track, and each
thread's scope spans and the counters beside them. With `gubbins/capture/gpu_passes` on, the GPU passes
have tracks of their own.

## Working with a coding agent

An agent that can use tools can look into the running game itself with
[Pitwall](docs/pitwall.md). For any other agent, copy a prompt.

If your agent has skills, copy the folders of [`addons/gubbins/skills`](addons/gubbins/skills) into its skills folder. For
Claude Code, that is `.claude/skills` in the project. The skill `redline` finds a performance problem, and proves that a change
made the game faster. The skill `pitwall` is for errors, wrong behaviour and input.

Every finding has **Copy prompt for an agent**. The prompt is plain Markdown, written for no one
agent in particular, so it works in any coding agent or chat. It states the task, what was measured
and how, where the game ran (as hardware classes, never a processor's or graphics card's model or a
machine's name; a headset is named), the scene and node, the rule and its guidance, how to verify the fix and re-measure it with the suite, the
before-and-after report to give, the constraints (keep the project's public API, measure before and
after) and the definition of done.

- By default, the prompt opens in a preview before anything reaches the clipboard (the Project Setting
  `gubbins/prompt/preview` can turn the preview off). The preview shows the exact text, its size against the cap and an approximate token count, what was redacted and what was cut
  to fit.
- A prompt is at most 12,000 characters by default (`gubbins/prompt/max_characters`). Over the cap,
  whole blocks are cut in a set order, so a table or a list is kept whole or left out. The core
  rules' prompts fit the default cap whole.
- Absolute paths, user names, host names, addresses and secrets are replaced before the text is
  shown, in the prompt and in the evidence bundle alike.
- From the preview, you can export the finding's evidence as JSON with the last 600 frames beside it
  as CSV. The files are written on worker threads, so no frame waits on the disk, and the prompt
  then gives the bundle's file name so you can attach it.
- The prompt is built from a template resource, and a project can supply its own.
- Where the advisor recommends a change, **Copy rewrite prompt** gives a second prompt for that change
  alone, with the lines of the script that it read and the steps to follow.

![The preview of a prompt, ready to copy](docs/images/prompt-preview.png)

From code, build the prompt of a `GubbinsFinding` (here `finding`):

```gdscript
var evidence: GubbinsEvidence = GubbinsEvidence.gather(finding)
var prompt: GubbinsPrompt = GubbinsPromptBuilder.new().build(evidence)
print(prompt.get_character_count(), " characters, about ", prompt.get_token_estimate(), " tokens")
```

## Example prompts

These are prompts exactly as the suite builds them, taken from the golden files its tests check
against (`project/tests/prompts/`). Those tests feed each rule fixed figures, so the numbers below
are test figures and do not come from a game. Where a prompt is trimmed here, a line in square
brackets says what was left out.

<details>
<summary><b>CPU-NODES-001</b>: too many nodes process every frame (the whole prompt)</summary>

````markdown
# Fix a performance problem in this Godot project: Too many nodes process every frame

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-NODES-001** (version 1, warning, area cpu): Too many nodes process every frame. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Game logic: 3.0 of 6.0 ms
- Cost: 0.50 ms a frame over its budget
- The rule fires when: `nodes_processing > budget.nodes_processing for 3s`

| Metric | Value | How it was read |
|---|---|---|
| `nodes_processing` | 1,500 | at the window's end |
| `nodes_physics_processing` | 0 | at the window's end |
| `budget.nodes_processing` | 1,000 | the game's budget |
| `process.mean` | 1.00 ms | mean of every frame in the 1 s window |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/nodes_processing.tscn`
- Node: `/root/NodesProcessing`

The developer will attach the evidence bundle `CPU-NODES-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

More nodes have their process or physics process switched on than the budget allows. Each call costs its dispatch from the engine to the script however little it does, so thousands of small _process calls cost the main thread time every frame, even when most of them return at once.

## Likely causes

- Every instance of a common scene (an enemy, a pickup, a projectile, a UI item) has a _process that runs whether or not it has anything to do.
- Nodes off screen, asleep or far away keep processing.
- A script defines _process or _physics_process only to check a condition that rarely changes.

## Check first

1. Find the scripts with _process or _physics_process that are instanced most often (the Remote scene tree while the game runs shows the instances).
2. For each, ask whether it needs to run every frame, or only on an event, a timer or while visible.
3. Check the Profiler for script functions called thousands of times a frame.

## Fixes and their trade-offs

1. Switch processing off where it is not needed: set_process(false) and set_physics_process(false), and on again when the node has work. Trade-off: The node must be told when to start again, by a signal or its owner.
2. Use a VisibleOnScreenNotifier3D or VisibleOnScreenEnabler3D (2D: the 2D ones) to stop nodes off screen. Trade-off: Anything that must act off screen (AI that hunts the player, timers) needs another way to keep going.
3. Have one manager node update many plain objects in a loop instead of each object processing itself. Trade-off: Less of the per-node convenience: the manager owns the objects' updates and their order.
4. Replace many identical visual nodes with a MultiMeshInstance3D, or drive them through the servers. Trade-off: They are no longer nodes: no per-instance scripts, signals or collision without building them yourself.

## Documentation

- [Performance](https://docs.godotengine.org/en/stable/tutorials/performance/index.html)
- [CPU optimisation](https://docs.godotengine.org/en/stable/tutorials/performance/cpu_optimization.html)
- [Idle and physics processing](https://docs.godotengine.org/en/stable/tutorials/scripting/idle_and_physics_processing.html)
- [Avoid using nodes for everything](https://docs.godotengine.org/en/stable/tutorials/best_practices/node_alternatives.html)
- [Optimisation using MultiMeshes](https://docs.godotengine.org/en/stable/tutorials/performance/using_multimesh.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
nodes_processing <= budget.nodes_processing * 0.9 for 5s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **CPU-NODES-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when CPU-NODES-001 is not raised again, or, once it resolves, it is marked verified.

## The before-and-after report

There is no baseline of this scene. Before you change anything, write a benchmark of it (a `GubbinsBenchmark` resource) and save a baseline:

`godot --path . --script res://addons/gubbins/benchmark/run.gd -- --benchmark=<path> --save-baseline=<name>`

After the change, run that benchmark again the same way with `--baseline=<name>` in place of `--save-baseline`, and give the table it prints. Say so where it shows no significant change.

## Constraints

- Keep the project's public API: the names, signals, exported properties and scene paths that other code, scenes or saved data rely on.
- Measure before and after the change, the same way, and report both.
- Change only what this finding needs. Report anything else you notice rather than changing it.

## Definition of done

- The cause is named, with the evidence in this project that shows it.
- The fix is made, and its trade-off is stated.
- A re-measure shows CPU-NODES-001 no longer raised, or verified, and the figures before and after are reported.
````

</details>

<details>
<summary><b>GPU-COMPILE-001</b>: pipelines compile while frames draw (trimmed)</summary>

````markdown
# Fix a performance problem in this Godot project: Pipelines compile while frames draw, and the frames hitch

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **GPU-COMPILE-001** (version 1, warning, area gpu): Pipelines compile while frames draw, and the frames hitch. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Held by VSync at 60 FPS
- Cost: 23.33 ms a frame over its budget
- The rule fires when: `slope(compiles_draw, 1s) > 0 for 2s`

| Metric | Value | How it was read |
|---|---|---|
| `compiles_draw` | 16 | at the window's end |
| `compiles_specialisation` | 30 | at the window's end |
| `frame.worst` | 40.00 ms | over the last 1,200 frames, at the window's end |

[Trimmed here: "Where the game ran", "Where it happened", "What the finding means" and "Likely causes".]

## Check first

1. Watch the Monitors tab's pipeline compilation counters (Draw, Specialisation) while reproducing the hitch: which rise at the moment it happens?
2. Note what appears on screen for the first time at that moment.
3. Check the Project Settings under rendering/shaders: whether the shader cache is on, and whether ubershaders are in use.

## Fixes and their trade-offs

1. Show what will appear before play starts: draw each material, effect and particle once during a loading screen (off camera or behind it), so its pipelines compile there. Trade-off: Longer loading, and the list of what to warm must be kept up to date as content changes.
2. Share materials: use fewer shaders with parameters (and per-instance uniforms) instead of many unique ones. Trade-off: Less freedom per object; a shared shader with many branches can cost more per pixel.
3. Keep the shader cache on, so a pipeline compiled on one run is loaded on the next. Trade-off: The first run on each machine and driver still compiles; the cache uses disk space.
4. Load scenes before they are needed (ResourceLoader.load_threaded_request) and warm their materials at that time. Trade-off: More memory held while the scene waits to be used.

[Trimmed here: "Documentation", "Verify the fix", "The before-and-after report", "Constraints" and "Definition of done".]
````

</details>

<details>
<summary><b>CPU-SCRIPT-001</b>: scripts and nodes take longer than their budget (trimmed)</summary>

````markdown
# Fix a performance problem in this Godot project: Scripts and nodes take longer than their budget

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-SCRIPT-001** (version 1, warning, area cpu): Scripts and nodes take longer than their budget. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Game logic: 6.0 of 9.0 ms
- Cost: 2.00 ms a frame over its budget
- The rule fires when: `process.mean > budget.process_ms for 3s`

| Metric | Value | How it was read |
|---|---|---|
| `process.mean` | 6.00 ms | mean of every frame in the 1 s window |
| `process.p99` | 2.00 ms | over the last 1,200 frames, at the window's end |
| `budget.process_ms` | 4.00 ms | the game's budget |
| `nodes_processing` | 50 | at the window's end |

[Trimmed here: every section from "Where the game ran" to "Definition of done".]
````

</details>

## Quick start

There is no packaged release yet, so build the library first (below). Then:

1. Put the addon and the library that you built into your project. This replaces `addons/gubbins/` in
   the project:

   ```
   python tools/stage_project.py --bin <build folder>/addons/gubbins/bin --project <your project>
   ```

   Godot loads a GDExtension by itself: there is no plugin to enable.
2. Show the panel and the overlay over your game:

   ```gdscript
   var layer := CanvasLayer.new()
   add_child(layer)

   var panel := GubbinsPanelView.new()
   panel.size.x = 440
   panel.set_anchors_and_offsets_preset(Control.PRESET_LEFT_WIDE, Control.PRESET_MODE_KEEP_WIDTH, 16)
   layer.add_child(panel)

   var overlay := GubbinsOverlay.new()
   overlay.corner = GubbinsOverlay.CORNER_TOP_RIGHT
   layer.add_child(overlay)
   ```

3. Add the findings view on the same layer, beside the panel:

   ```gdscript
   var view := GubbinsFindingsView.new()
   view.position = Vector2(472, 16)
   view.size = Vector2(440, 600)
   layer.add_child(view) # with no diagnosis given, it makes its own from the project's rule packs
   ```

4. Show and hide each with `visible`. Bind that to a key or a debug menu of your own: the suite
   ships no hotkeys yet. A hidden board or view stops all of its work.

The sample project in `project/` shows it all: its main scene (`project/demo/demo.tscn`) puts the
panel and the findings view over a broken scene with one fixable fault, and `project/diagnose/`
holds one scene for each core rule.

**Building.** CMake and Ninja over godot-cpp, with a C++20 compiler (MSVC on Windows, GCC or Clang
on Linux) and Python. See [docs/building.md](docs/building.md).

## What is planned

These are not built yet. Those with an issue link to it.

- **A two-way host seam** ([#1](https://github.com/BootBlock/godotGubbins/issues/1)): signals from
  the suite when it is shown or hidden, and when a capture or a benchmark starts (a diagnosis already
  signals each finding that it raises, resolves or verifies); and markers and hints from the game (loading, streaming, a set piece), stored in captures, hitch
  records and the trace, so a spike is read against what caused it.
- **More kinds of diagnostics left on in normal play**
  ([#3](https://github.com/BootBlock/godotGubbins/issues/3)): the core pack finds a log that never
  stops, and log functions that run while their switch is off. Debug overlays are still to come, and so
  are timers, threads and file writes that only diagnostics need
  ([#16](https://github.com/BootBlock/godotGubbins/issues/16)).
- **Measured gains for the advisor** ([#2](https://github.com/BootBlock/godotGubbins/issues/2)), from
  measured pairs of code before and after a rewrite, on each platform.
- **More for headsets:** texel density ([#6](https://github.com/BootBlock/godotGubbins/issues/6)), the
  size of UI text ([#7](https://github.com/BootBlock/godotGubbins/issues/7)), the active LOD
  ([#8](https://github.com/BootBlock/godotGubbins/issues/8)), comfort
  ([#9](https://github.com/BootBlock/godotGubbins/issues/9)) and a gaze heat map
  ([#10](https://github.com/BootBlock/godotGubbins/issues/10)).
- **Later:** hotkeys; an editor dock and a remote mode for a game running on another device; frame
  pacing; a network strip; a bridge to Tracy and Perfetto for engines built with a profiler; and a
  diff of two captures.

## Platforms

Godot 4.8. Windows x86_64 and Linux x86_64. Other platforms may follow later.

## Documentation

- [docs/redline.md](docs/redline.md): the panel and the overlay, layouts, pins, budgets, palettes,
  your own figures, and its cost.
- [docs/diagnose.md](docs/diagnose.md): "Bound by", the rules engine, the trigger language and its
  metrics, packs and overrides, and the core pack.
- [docs/guide.md](docs/guide.md): guidance, verified fixes, the prompt and its template, the
  findings view, the preview, the redactor and the evidence bundle.
- [docs/capture.md](docs/capture.md): cost scopes, captures, the hitch recorder and the export.
- [docs/counters.md](docs/counters.md): the process, machine and GPU counters on each platform.
- [docs/gpu_passes.md](docs/gpu_passes.md): marking a pass, recording a run, and the live figures.
- [docs/benchmark.md](docs/benchmark.md): benchmarks, limits, baselines and the report of a change.
- [docs/advisor.md](docs/advisor.md): the rewrites, the evidence behind each, and the rewrite prompt.
- [docs/pitwall.md](docs/pitwall.md): the server for coding agents, its set-up, tools, errors, limits
  and privacy.
- [docs/xr.md](docs/xr.md): a headset's figures, its session and its budget.
- [docs/theme.md](docs/theme.md): the default theme.
- [docs/building.md](docs/building.md): building from source, the native tests and module switches.

## Known issues

- Godot 4.8's headless import (`godot --headless --import`) crashes as it exits when it finds a
  GDExtension for the first time; the editor does not. Its import work is complete, and the next run
  is unaffected. To avoid it in CI, open the project in the editor once, or list the extension in
  `.godot/extension_list.cfg` (one line: `res://addons/gubbins/gubbins.gdextension`) before the
  first headless import.

## Feedback

Bug reports, feature requests and performance problems are very welcome as
[issues](https://github.com/BootBlock/godotGubbins/issues/new/choose). The project does not take
code contributions; [CONTRIBUTING.md](CONTRIBUTING.md) explains why and how to help.

## Licence

MIT. See [LICENSE](LICENSE) and [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

© Joe Cox, 2026 - 2027
