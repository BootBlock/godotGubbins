# Fix a performance problem in this Godot project: Physics takes longer than its budget

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **PHYS-COST-001** (version 1, warning, area physics): Physics takes longer than its budget. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Physics: 6.0 of 9.0 ms
- Cost: 2.00 ms a frame over its budget
- The rule fires when: `physics.mean > budget.physics_ms for 3s`

| Metric | Value | How it was read |
|---|---|---|
| `physics.mean` | 6.00 ms | mean of every frame in the 1 s window |
| `budget.physics_ms` | 4.00 ms | the game's budget |
| `physics_ticks` | 60 | at the window's end |
| `max_physics_steps` | 8 | at the window's end |
| `physics_3d_active` | 5 | at the window's end |
| `physics_3d_pairs` | 10 | at the window's end |
| `physics_3d_islands` | 3 | at the window's end |
| `physics_2d_active` | 0 | at the window's end |
| `physics_2d_pairs` | 0 | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/physics_cost.tscn`
- Node: `/root/PhysicsCost`

The developer will attach the evidence bundle `PHYS-COST-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The physics steps take longer than their budget. Past it the game can fall behind: a frame that runs late runs more physics steps to catch up (up to the max steps per frame), which makes it later still, and the game slows down or stutters.

## Likely causes

- Many active bodies, or bodies that never sleep.
- Complex collision shapes: concave (trimesh) shapes on moving bodies, or detailed convex shapes where primitives would do.
- Many pairs of shapes in contact, such as piles of bodies or large overlapping areas.
- Expensive work in _physics_process scripts, or many ray and shape queries each step.
- A high physics tick rate.

## Check first

1. Read the Monitors tab's physics figures (active objects, collision pairs, islands) and the godotGubbins figures physics_3d_active and physics_3d_pairs.
2. Check the Profiler for time in _physics_process functions, apart from the physics engine's own time.
3. Check the shapes used on moving bodies and areas, and whether bodies are allowed to sleep.

## Fixes and their trade-offs

1. Use primitive shapes (box, sphere, capsule) or simple convex hulls on moving bodies; keep concave shapes for static geometry. Trade-off: Collision matches the visual mesh less closely.
2. Let bodies sleep (can_sleep), freeze or remove those far from the player, and reduce areas that overlap many bodies. Trade-off: Woken or far objects may behave differently from the rest of the world.
3. Use collision layers and masks so only the bodies that must interact are tested. Trade-off: Layers must be planned and kept consistent.
4. Use Jolt Physics for 3D (physics/3d/physics_engine) where the project still uses Godot Physics. Trade-off: Some behaviour differs between the two engines; test the game's feel after switching.
5. Lower the physics tick rate where the game allows, with interpolation on to keep motion smooth. Trade-off: Less precise collision for fast objects; tunnelling needs continuous collision detection.

## Documentation

- [Troubleshooting physics issues](https://docs.godotengine.org/en/stable/tutorials/physics/troubleshooting_physics_issues.html)
- [Using Jolt Physics](https://docs.godotengine.org/en/stable/tutorials/physics/using_jolt_physics.html)
- [Collision shapes (3D)](https://docs.godotengine.org/en/stable/tutorials/physics/collision_shapes_3d.html)
- [Physics introduction](https://docs.godotengine.org/en/stable/tutorials/physics/physics_introduction.html)
- [Performance](https://docs.godotengine.org/en/stable/tutorials/performance/index.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
physics.mean <= budget.physics_ms * 0.9 for 5s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **PHYS-COST-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when PHYS-COST-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows PHYS-COST-001 no longer raised, or verified, and the figures before and after are reported.
