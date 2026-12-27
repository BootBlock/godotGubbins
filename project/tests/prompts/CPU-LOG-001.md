# Fix a performance problem in this Godot project: The game prints messages all the time

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-LOG-001** (version 1, warning, area cpu): The game prints messages all the time. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Game logic: 3.0 of 6.0 ms
- Cost: none in frame time
- The rule fires when: `log.per_second > 20 for 5s`

| Metric | Value | How it was read |
|---|---|---|
| `log.per_second` | 30 | at the window's end |
| `log.per_frame` | 1 | at the window's end |
| `process.mean` | 1.00 ms | mean of every frame in the 1 s window |

Where it comes from:
- `res://spawner.gd:12: about 80% of the messages`
- `res://enemy.gd:40: about 20% of the messages`

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/log_volume.tscn`
- Node: `/root/LogVolume`

The developer will attach the evidence bundle `CPU-LOG-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The game prints more than twenty messages a second, and has done so for five seconds. The engine makes the text of each message, then writes it to the console and to the log file, on the thread that prints it. Messages at this rate usually come from a diagnostic that somebody left on.

## Likely causes

- A print() in _process, in _physics_process or in a function that they call.
- A trace that writes a line for each object or each physics step.
- A debug mode that is on by default, or that no setting can turn off.

## Check first

1. Read the places that the finding names: they are the script lines that print most.
2. For each one, ask who reads the message in normal play. If nobody does, it is a diagnostic.
3. Look for the code that prepares the message: it costs time too, also where a later check stops the print.

## Fixes and their trade-offs

1. Put each diagnostic behind a setting or a development switch that is off by default. With the switch off, make nothing for it: no node, no timer, no thread and no _process. Trade-off: A test or a tool that needs the output must set the switch itself.
2. Print when a value changes, not each frame. Trade-off: The log no longer shows how long a value stayed the same, unless the message gives the time.
3. Show a value that changes each frame as a custom monitor (Performance.add_custom_monitor) instead of printing it. Trade-off: The value is shown only while the game runs, and is not in the log file.
4. Keep push_error() and push_warning() for the faults that the game must report. This rule does not count them. Trade-off: None, but a warning that repeats each frame has the same cost as a print.

## Documentation

- [Logging](https://docs.godotengine.org/en/stable/tutorials/scripting/logging.html)
- [Performance (custom monitors)](https://docs.godotengine.org/en/stable/classes/class_performance.html)
- [Idle and physics processing](https://docs.godotengine.org/en/stable/tutorials/scripting/idle_and_physics_processing.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
log.per_second <= 2 for 5s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **CPU-LOG-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when CPU-LOG-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows CPU-LOG-001 no longer raised, or verified, and the figures before and after are reported.
