# Fix a performance problem in this Godot project: Memory keeps rising while the counts stay level

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **MEM-GROWTH-001** (version 1, warning, area memory): Memory keeps rising while the counts stay level. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Waiting: work 4.0 of 16.7 ms
- Cost: none in frame time
- The rule fires when: `slope(static_memory, 30s) > 20480 and slope(orphan_nodes, 30s) <= 0.5 and slope(resources, 30s) <= 0.5 and slope(objects, 30s) <= 10 for 60s`

| Metric | Value | How it was read |
|---|---|---|
| `static_memory` | 100.5 MiB | at the window's end |
| `slope(static_memory, 30s)` | 58.6 KiB a second | how fast it changes, over the last windows |
| `slope(objects, 30s)` | 0 a second | how fast it changes, over the last windows |
| `slope(resources, 30s)` | 0 a second | how fast it changes, over the last windows |
| `nodes` | 300 | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/memory_growth.tscn`
- Node: `/root/MemoryGrowth`

The developer will attach the evidence bundle `MEM-GROWTH-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The memory of the game kept rising for about a minute, and the numbers of objects, resources and orphan nodes hardly rose. So something other than nodes and resources grows: most often an array, a dictionary or a text that the game adds to and never shortens. A cache or a level that still loads looks the same until it is full.

## Likely causes

- A log, a history or a list of events that gets an element again and again and never loses one.
- A dictionary with a key for each enemy, shot or position, whose keys stay after their owner is gone.
- A cache without a largest size.
- A text that gets longer with each message.
- A plugin or C# code that keeps its own memory.

## Check first

1. Run `res://addons/gubbins/tools/watch_memory.gd` on the scene: it names the lists that grow and says where they are.
2. Let the game run for some minutes more. A cache becomes level when it is full, and a leak never does.
3. Search the scripts for append(), push_back() and assignments to a new key, and find what removes each element.

## Fixes and their trade-offs

1. Remove the elements that nothing needs any more, or keep only the newest ones. Trade-off: What was removed is gone. Write it to a file first if the game needs all of it.
2. Clear the list when its level, wave or fight ends. Trade-off: The list can still become large within one level.
3. Give a cache a largest size, and remove the oldest element when it is full. Trade-off: An element that was removed must be made again when it is needed.

## Documentation

- [Debugger panel (Monitors)](https://docs.godotengine.org/en/stable/tutorials/scripting/debug/debugger_panel.html)
- [Performance (the monitors)](https://docs.godotengine.org/en/stable/classes/class_performance.html)
- [Array](https://docs.godotengine.org/en/stable/classes/class_array.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
slope(static_memory, 30s) <= 2048 for 60s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **MEM-GROWTH-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when MEM-GROWTH-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows MEM-GROWTH-001 no longer raised, or verified, and the figures before and after are reported.
