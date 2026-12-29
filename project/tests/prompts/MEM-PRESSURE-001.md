# Fix a performance problem in this Godot project: The machine is almost out of RAM

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **MEM-PRESSURE-001** (version 1, critical, area memory): The machine is almost out of RAM. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Memory: 0.3 GB available
- Cost: not measured
- The rule fires when: `machine_physical_free < budget.machine_physical_free_bytes for 5s`

| Metric | Value | How it was read |
|---|---|---|
| `machine_physical_free` | 286.1 MiB | at the window's end |
| `machine_physical` | 14.9 GiB | at the window's end |
| `budget.machine_physical_free_bytes` | 512.0 MiB | the game's budget |
| `static_memory` | 95.4 MiB | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/memory_pressure.tscn`
- Node: `/root/MemoryPressure`

The developer will attach the evidence bundle `MEM-PRESSURE-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The machine had little free RAM for some seconds, for all of its programs together. The system then moves memory to the disk, which a game feels as long frames.

## Likely causes

- The game loads more than the machine can hold: whole levels, sounds that are not compressed, or large images.
- A cache or a list in the game grows and never shrinks.
- Another program takes the memory, such as a browser, an editor or a second copy of the game.

## Check first

1. Look at the game's own share in the task manager of the system. If it is small, another program takes the memory.
2. Run res://addons/gubbins/tools/watch_memory.gd on the scene, to see if the game's memory grows.
3. Repeat the measurement with the other programs closed.

## Fixes and their trade-offs

1. Make the game's own caches smaller when this finding is raised. Trade-off: What was removed must be loaded or made again.
2. Load only what the present place needs, and free the rest. Trade-off: Loading needs time, so it must begin before the player arrives.
3. Lower the machine's need: compress sounds and textures, and use smaller ones on small machines. Trade-off: A smaller texture or a compressed sound can lose detail.

## Documentation

- [Performance (the monitors)](https://docs.godotengine.org/en/stable/classes/class_performance.html)
- [Background loading](https://docs.godotengine.org/en/stable/tutorials/io/background_loading.html)
- [Importing audio samples](https://docs.godotengine.org/en/stable/tutorials/assets_pipeline/importing_audio_samples.html)

## Verify the fix

After the finding resolves, the fix is verified when this stays true. Where it names no time, the time of the rule counts:

```
machine_physical_free >= budget.machine_physical_free_bytes * 2 for 10s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **MEM-PRESSURE-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when MEM-PRESSURE-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows MEM-PRESSURE-001 no longer raised, or verified, and the figures before and after are reported.
