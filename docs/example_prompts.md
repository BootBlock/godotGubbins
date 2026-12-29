# Example prompts

[Prompts for a coding agent](prompts.md) says how these are made.

These are prompts exactly as the suite builds them, taken from the golden files its tests check
against (`project/tests/prompts/`). Those tests feed each rule fixed figures, so the numbers below
are test figures and do not come from a game. Where a prompt is trimmed here, a line in square
brackets says what was left out.

- [CPU-NODES-001](#cpu-nodes-001-too-many-nodes-process-every-frame-the-whole-prompt)
- [GPU-COMPILE-001](#gpu-compile-001-pipelines-compile-while-frames-draw-trimmed)
- [CPU-SCRIPT-001](#cpu-script-001-scripts-and-nodes-take-longer-than-their-budget-trimmed)

## CPU-NODES-001: too many nodes process every frame (the whole prompt)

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

## GPU-COMPILE-001: pipelines compile while frames draw (trimmed)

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

## CPU-SCRIPT-001: scripts and nodes take longer than their budget (trimmed)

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
