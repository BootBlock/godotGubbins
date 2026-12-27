# Fix a performance problem in this Godot project: Functions that only print run while their switch is off

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-LOG-002** (version 1, info, area cpu): Functions that only print run while their switch is off. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Game logic: 3.0 of 6.0 ms
- Cost: 0.20 ms a frame over its budget
- The rule fires when: `log.idle_hooks > 0 for 6s`

| Metric | Value | How it was read |
|---|---|---|
| `log.idle_hooks` | 200 | at the window's end |
| `nodes_processing` | 50 | at the window's end |
| `process.mean` | 1.00 ms | mean of every frame in the 1 s window |

Where it comes from:
- `res://enemy.gd:41: _process does nothing while trace is off (nodes: 200)`

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/idle_log.tscn`
- Node: `/root/IdleLog`

The developer will attach the evidence bundle `CPU-LOG-002-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

Some nodes have a _process or a _physics_process that does nothing but print, and only while a variable of the script allows it. The variable does not allow it now. The engine still calls the function on each of these nodes, each frame or each physics step, and nothing comes of it.

## Likely causes

- A trace with a switch that is checked inside _process, so the switch stops the output but not the call.
- A debug variable that each copy of a scene has, so each copy adds a call.
- A diagnostic from past work that nobody removed.

## Check first

1. Read the places that the finding names: each is a function, with its variable and the number of nodes that it runs on.
2. Find the code that sets the variable. If nothing sets it, the function can go.
3. Look at the number of nodes: one call costs little, and a thousand calls cost a thousand times as much.

## Fixes and their trade-offs

1. Stop the calls while the function prints nothing: call set_process() or set_physics_process() in _ready(), with true only if the switch lets the function print. Do this again each time the switch changes. Trade-off: Code that sets the variable directly no longer starts the output. Give the variable a setter that makes the call.
2. Move the diagnostic to a node of its own, and add that node only while the switch is on. Trade-off: The node must get what it prints from outside, so it needs a reference to the object that it watches.
3. Remove the function if nobody uses the output any more. Trade-off: The next person who needs the trace must write it again.

## Documentation

- [Idle and physics processing](https://docs.godotengine.org/en/stable/tutorials/scripting/idle_and_physics_processing.html)
- [Node (set_process)](https://docs.godotengine.org/en/stable/classes/class_node.html)
- [GDScript basics (properties)](https://docs.godotengine.org/en/stable/tutorials/scripting/gdscript/gdscript_basics.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
log.idle_hooks == 0 for 6s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **CPU-LOG-002** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when CPU-LOG-002 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows CPU-LOG-002 no longer raised, or verified, and the figures before and after are reported.
