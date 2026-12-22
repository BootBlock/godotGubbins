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

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/script_heavy.tscn`
- Node: `/root/ScriptHeavy`

The developer will attach the evidence bundle `CPU-SCRIPT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The process step (every _process call, every timer, tween and AnimationPlayer advanced in idle time, and every deferred call) takes longer than its budget, so it alone can make a frame miss its target. It is CPU time on the main thread, spent in your scripts or in the engine work they ask for.

## Likely causes

- A script does heavy work every frame that could run less often, or only when something changes: searches over many nodes (get_nodes_in_group, find_child), path finding, string building, or loops over large arrays.
- Many nodes each run a small _process, and their dispatch adds up.
- Work that belongs in the physics step (moving bodies, queries) runs in _process, or the other way round.
- Objects are created and freed every frame (instancing scenes, building arrays and dictionaries), so allocation and the scene tree's bookkeeping dominate.
- A signal or a setter fires far more often than it needs to, rebuilding UI or data each time.

## Check first

1. Open the Profiler (Debugger, Profiler), start it, reproduce the scene, and sort by Self time: the script functions at the top are the cost.
2. Turn on the Profiler's script functions view and compare the frame time with and without the scene's busiest nodes.
3. Check the Monitors tab's Process time against the frame: a steady cost points to per-frame work, spikes to work done in bursts.
4. Count how many nodes have processing on (the godotGubbins figure nodes_processing) and which scripts they run.

## Fixes and their trade-offs

1. Run the work only when its inputs change (a signal, a setter, a dirty flag) instead of every frame. Trade-off: Logic becomes event-driven: easier to miss an update, and harder to follow than a plain loop.
2. Spread periodic work over frames or a timer (every 0.1 s, or a slice of the objects each frame). Trade-off: Results lag by up to the interval; fine for AI and UI, wrong for input and anything the player sees move.
3. Cache what you look up (nodes with @onready, groups and queries) and reuse arrays and dictionaries instead of building new ones. Trade-off: Cached references must be kept valid when nodes are freed or moved.
4. Move heavy, self-contained work to a WorkerThreadPool task, and apply its result on the main thread. Trade-off: Threads need care: the scene tree is not thread-safe, so only data crosses, and results arrive a frame or more later.
5. Rewrite a measured hot loop in C++ (a GDExtension) or with engine calls that do the loop natively (PackedArray methods, servers). Trade-off: More code to build and maintain per platform; worth it only for a loop the profiler proves is the cost.

## Documentation

- [Performance](https://docs.godotengine.org/en/stable/tutorials/performance/index.html)
- [CPU optimisation](https://docs.godotengine.org/en/stable/tutorials/performance/cpu_optimization.html)
- [Idle and physics processing](https://docs.godotengine.org/en/stable/tutorials/scripting/idle_and_physics_processing.html)
- [The Profiler](https://docs.godotengine.org/en/stable/tutorials/scripting/debug/the_profiler.html)
- [Using multiple threads](https://docs.godotengine.org/en/stable/tutorials/performance/using_multiple_threads.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
process.mean <= budget.process_ms * 0.9 for 5s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **CPU-SCRIPT-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when CPU-SCRIPT-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows CPU-SCRIPT-001 no longer raised, or verified, and the figures before and after are reported.
