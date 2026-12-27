# Fix a performance problem in this Godot project: Too many draw calls for the CPU's share of rendering

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-DRAWCALLS-001** (version 1, warning, area cpu): Too many draw calls for the CPU's share of rendering. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: CPU rendering: 6.0 of 9.0 ms
- Cost: 2.00 ms a frame over its budget
- The rule fires when: `draw_calls > budget.draw_calls and draw.mean > budget.draw_ms and bound_by.gpu == 0 for 3s`

| Metric | Value | How it was read |
|---|---|---|
| `draw_calls` | 3,000 | at the window's end |
| `objects_drawn` | 300 | at the window's end |
| `primitives` | 100,000 | at the window's end |
| `draw.mean` | 6.00 ms | mean of every frame in the 1 s window |
| `budget.draw_calls` | 2,000 | the game's budget |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/draw_calls.tscn`
- Node: `/root/DrawCalls`

The developer will attach the evidence bundle `CPU-DRAWCALLS-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The scene asks for more draw calls than the budget, and the draw step (the CPU's work to prepare and submit them) takes longer than its own budget while the GPU is not what holds the frame. Each draw call costs the CPU time in the renderer and the driver, so many small meshes and materials cost more than a few large ones.

## Likely causes

- Many separate MeshInstance3D nodes of the same mesh (trees, rocks, props) each drawn on their own.
- Many materials or surfaces per object, each a draw call of its own.
- Nothing hides what the camera cannot see: no occlusion culling, no visibility ranges, everything drawn at every distance.
- Many shadow-casting lights, each drawing the casters again.

## Check first

1. Read the Monitors tab's draw calls and objects drawn, and see which part of the scene adds most of them by hiding branches of the tree.
2. Count the materials and surfaces on the most common meshes.
3. Check whether occlusion culling is on (Project Settings, rendering/occlusion_culling) and whether the scene has occluders.

## Fixes and their trade-offs

1. Draw repeated meshes as one MultiMeshInstance3D (or a GPUParticles3D for effects). Trade-off: Instances are not separate nodes: no per-instance scripts or culling, and the whole multimesh is drawn if any of it is visible.
2. Merge static meshes that share a material, and reduce the materials per mesh (texture atlases, one material where several differ only in colour). Trade-off: Merged meshes are culled as one; atlases take care to author and can bleed at mip levels.
3. Add occlusion culling (an OccluderInstance3D baked for the level) and visibility ranges (HLOD) for distant detail. Trade-off: Occluders must be baked and kept current; culling itself costs a little CPU each frame.
4. Reduce shadow casters: turn cast_shadow off where a shadow is not seen, and limit the lights with shadows. Trade-off: Some lighting fidelity lost; small objects may look less grounded.

## Documentation

- [Optimising 3D performance](https://docs.godotengine.org/en/stable/tutorials/performance/optimizing_3d_performance.html)
- [Optimisation using MultiMeshes](https://docs.godotengine.org/en/stable/tutorials/performance/using_multimesh.html)
- [Occlusion culling](https://docs.godotengine.org/en/stable/tutorials/3d/occlusion_culling.html)
- [Visibility ranges (HLOD)](https://docs.godotengine.org/en/stable/tutorials/3d/visibility_ranges.html)
- [Performance](https://docs.godotengine.org/en/stable/tutorials/performance/index.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
draw.mean <= budget.draw_ms * 0.9 for 5s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **CPU-DRAWCALLS-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when CPU-DRAWCALLS-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows CPU-DRAWCALLS-001 no longer raised, or verified, and the figures before and after are reported.
