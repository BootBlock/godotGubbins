# Fix a performance problem in this Godot project: The machine is almost out of commit memory

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **MEM-COMMIT-001** (version 1, critical, area memory): The machine is almost out of commit memory. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Memory: 0.3 GB available
- Cost: not measured
- The rule fires when: `machine_commit_free < budget.machine_commit_free_bytes for 5s`

| Metric | Value | How it was read |
|---|---|---|
| `machine_commit_free` | 286.1 MiB | at the window's end |
| `machine_commit_limit` | 37.3 GiB | at the window's end |
| `budget.machine_commit_free_bytes` | 512.0 MiB | the game's budget |
| `machine_physical_free` | 8.4 GiB | at the window's end |
| `static_memory` | 95.4 MiB | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/clean.tscn`
- Node: `/root/Clean`

The developer will attach the evidence bundle `MEM-COMMIT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

Commit memory is what the system promised to all programs, in RAM or in the page file. At 0 the next allocation fails and the game ends, also with much free RAM, because a promise counts before the memory is used.

## Likely causes

- The page file of Windows is off or small, so the commit limit is near the size of the RAM.
- The game reserves large buffers that it does not fill.
- A cache or a list in the game grows and never shrinks.
- Another program takes the memory, such as a browser, an editor or a second copy of the game.

## Check first

1. Compare the commit limit with the RAM of the machine. If they are nearly equal, the page file is off or small.
2. Look at the game's own commit size in the task manager of the system. If it is small, another program takes the memory.
3. Run res://addons/gubbins/tools/watch_memory.gd on the scene, to see if the game's memory grows.
4. Repeat the measurement with the other programs closed.

## Fixes and their trade-offs

1. Make the game's own caches smaller when this finding is raised. Trade-off: What was removed must be loaded or made again.
2. Load only what the present place needs, and free the rest. Trade-off: Loading needs time, so it must begin before the player arrives.
3. Reserve only the memory that the game fills, and let a buffer grow when it needs to. Trade-off: A buffer that grows is copied each time, so let it grow in large steps.

## Documentation

- [Performance (the monitors)](https://docs.godotengine.org/en/stable/classes/class_performance.html)
- [Background loading](https://docs.godotengine.org/en/stable/tutorials/io/background_loading.html)
- [Importing audio samples](https://docs.godotengine.org/en/stable/tutorials/assets_pipeline/importing_audio_samples.html)

## Verify the fix

After the finding resolves, the fix is verified when this stays true. Where it names no time, the time of the rule counts:

```
machine_commit_free >= budget.machine_commit_free_bytes * 2 for 10s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **MEM-COMMIT-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when MEM-COMMIT-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows MEM-COMMIT-001 no longer raised, or verified, and the figures before and after are reported.
