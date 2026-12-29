# Fix a performance problem in this Godot project: Moving bodies jitter: physics is not interpolated

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **PHYS-JITTER-001** (version 1, warning, area physics): Moving bodies jitter: physics is not interpolated. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Waiting: work 3.0 of 6.9 ms
- Cost: none in frame time
- The rule fires when: `physics_interpolation == 0 and physics_3d_active + physics_2d_active + nodes_physics_processing > 0 and max(frame_cap - 1000 / physics_ticks, 1000 / physics_ticks - frame_cap) > 0.5 for 3s`

| Metric | Value | How it was read |
|---|---|---|
| `physics_interpolation` | off | at the window's end |
| `physics_ticks` | 60 | at the window's end |
| `frame_cap` | 6.94 ms | at the window's end |
| `physics_3d_active` | 5 | at the window's end |
| `physics_2d_active` | 0 | at the window's end |
| `nodes_physics_processing` | 0 | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/physics_jitter.tscn`
- Node: `/root/PhysicsJitter`

The developer will attach the evidence bundle `PHYS-JITTER-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

Physics interpolation is off while bodies move and the frame rate differs from the physics rate. Without interpolation a body is drawn where the last physics step left it, so on frames with no physics step it does not move and on others it jumps: motion stutters, most visibly on high refresh rate displays or with an uncapped frame rate.

## Likely causes

- physics/common/physics_interpolation is off (its default).
- The display's refresh rate or the frame cap differs from the physics tick rate (60 by default).
- Cameras or objects moved in _process follow bodies moved in _physics_process, so the two disagree from frame to frame.

## Check first

1. Check physics/common/physics_interpolation in the Project Settings.
2. Compare the physics tick rate with the frame rate the game runs at (the godotGubbins figures physics_ticks and frame_cap).
3. Check where moving objects and the camera are moved: _process or _physics_process.

## Fixes and their trade-offs

1. Turn physics interpolation on (physics/common/physics_interpolation), and move physics objects only in _physics_process. Trade-off: Objects are drawn up to one physics step behind; teleports need reset_physics_interpolation() so they do not slide.
2. Raise the physics tick rate to the display's rate or above. Trade-off: Physics costs more CPU in step with the rate.
3. Cap the frame rate to the physics rate or a whole multiple of it. Trade-off: A lower frame rate on fast displays.

## Documentation

- [Physics interpolation](https://docs.godotengine.org/en/stable/tutorials/physics/interpolation/index.html)
- [Using physics interpolation](https://docs.godotengine.org/en/stable/tutorials/physics/interpolation/using_physics_interpolation.html)
- [Idle and physics processing](https://docs.godotengine.org/en/stable/tutorials/scripting/idle_and_physics_processing.html)
- [Troubleshooting physics issues](https://docs.godotengine.org/en/stable/tutorials/physics/troubleshooting_physics_issues.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
physics_interpolation == 1 or max(frame_cap - 1000 / physics_ticks, 1000 / physics_ticks - frame_cap) <= 0.5 for 3s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **PHYS-JITTER-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when PHYS-JITTER-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows PHYS-JITTER-001 no longer raised, or verified, and the figures before and after are reported.
