# Fix a performance problem in this Godot project: Orphan nodes, resources or objects keep rising: a leak

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **MEM-LEAK-001** (version 1, critical, area memory): Orphan nodes, resources or objects keep rising: a leak. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Waiting: work 4.0 of 16.7 ms
- Cost: none in frame time
- The rule fires when: `slope(orphan_nodes, 5s) > 0.5 or slope(resources, 5s) > 0.5 or slope(objects, 5s) > 10 for 20s`

| Metric | Value | How it was read |
|---|---|---|
| `orphan_nodes` | 35 | at the window's end |
| `slope(orphan_nodes, 5s)` | 1 a second | how fast it changes, over the last windows |
| `resources` | 500 | at the window's end |
| `slope(resources, 5s)` | 0 a second | how fast it changes, over the last windows |
| `objects` | 5,000 | at the window's end |
| `slope(objects, 5s)` | 0 a second | how fast it changes, over the last windows |
| `nodes` | 300 | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/leak.tscn`
- Node: `/root/Leak`

The developer will attach the evidence bundle `MEM-LEAK-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The count of orphan nodes (nodes removed from the tree but never freed), resources or objects has kept rising for twenty seconds. Godot's documentation names a rising orphan node count a leak: each one holds memory, and its scripts' references keep more alive, so the game's memory grows until it slows down or runs out.

## Likely causes

- Nodes removed with remove_child() and never freed (queue_free() or free()), or kept in an array after they leave the tree.
- Scenes instanced and never added to the tree, or never freed after use.
- Objects (Object, not RefCounted) created with new() and never freed.
- Cyclic references between RefCounted objects, which are never freed automatically.
- Resources loaded or duplicated every time they are used, and kept in a cache that is never cleared.

## Check first

1. Watch the Monitors tab's Orphan Nodes, Objects and Resources counts while repeating an action: the one that rises with the action is the leak's.
2. Call print_orphan_nodes() (in a debug build) after the count has risen, to list the orphans and their types.
3. Search the scripts for remove_child() calls and Object.new() calls, and check each one's matching free.

## Fixes and their trade-offs

1. Free nodes when they are done with: queue_free() rather than only remove_child(), and free scenes that are never added. Trade-off: A freed node cannot be reused; keep a pool if reuse matters, and free the pool when it goes.
2. Break reference cycles between RefCounted objects with weakref() or by clearing a reference when done. Trade-off: Code must handle a weak reference whose target is gone.
3. Free plain Objects explicitly, or make them RefCounted so they free themselves. Trade-off: RefCounted objects must not form cycles.
4. Load shared resources once and reuse them; clear caches when their contents are no longer needed. Trade-off: A cache that holds less may load again later.

## Documentation

- [Debugger panel (Monitors and the Visual Profiler)](https://docs.godotengine.org/en/stable/tutorials/scripting/debug/debugger_panel.html)
- [Node (queue_free and print_orphan_nodes)](https://docs.godotengine.org/en/stable/classes/class_node.html)
- [RefCounted](https://docs.godotengine.org/en/stable/classes/class_refcounted.html)
- [Performance (the monitors)](https://docs.godotengine.org/en/stable/classes/class_performance.html)
- [General optimisation tips](https://docs.godotengine.org/en/stable/tutorials/performance/general_optimization.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
slope(orphan_nodes, 5s) <= 0 and slope(resources, 5s) <= 0.1 and slope(objects, 5s) <= 2 for 30s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **MEM-LEAK-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when MEM-LEAK-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows MEM-LEAK-001 no longer raised, or verified, and the figures before and after are reported.
