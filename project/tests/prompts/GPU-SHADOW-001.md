# Fix a performance problem in this Godot project: Shadows take much of the GPU's time

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **GPU-SHADOW-001** (version 1, warning, area gpu): Shadows take much of the GPU's time. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: GPU: 16.0 of 16.7 ms
- Cost: 3.00 ms a frame over its budget
- The rule fires when: `gpu > budget.gpu_ms and shadow_primitives >= visible_primitives for 3s`

| Metric | Value | How it was read |
|---|---|---|
| `gpu` | 16.00 ms | sampled 4 times a second, meaned over the window |
| `shadow_lights` | 1 | at the window's end |
| `shadow_draw_calls` | 50 | at the window's end |
| `shadow_primitives` | 300,000 | at the window's end |
| `visible_primitives` | 100,000 | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/shadows.tscn`
- Node: `/root/Shadows`

The developer will attach the evidence bundle `GPU-SHADOW-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The GPU takes longer than its budget, and the shadow passes draw at least as many primitives as the camera does: shadows are at least half of the geometry the GPU draws. An omni light's shadow draws the scene around it up to six times and a directional light's up to four (one each split), so a few shadowed lights can multiply the scene's cost.

## Likely causes

- Several omni or spot lights with shadows on, overlapping the visible area.
- A directional light with four splits and a long max distance, drawing far geometry into each split.
- High-detail meshes cast shadows where a simpler shape would do, or small objects cast shadows no one sees.
- Large shadow atlas or shadow map sizes, or soft shadow filtering at a high quality.

## Check first

1. Compare the godotGubbins figures shadow_primitives and visible_primitives, and shadow_lights: how many lights cast shadows?
2. Turn shadows off light by light and watch the GPU time to find the costly ones.
3. Check the DirectionalLight3D's split count and max distance, and the project's shadow sizes and filter quality (rendering/lights_and_shadows).

## Fixes and their trade-offs

1. Turn shadows off on lights that do not need them, and on meshes whose shadow is not seen (cast_shadow off). Trade-off: Less grounded small objects and less depth from fill lights.
2. Reduce the directional shadow's splits and max distance, and use distance fade on omni and spot shadows. Trade-off: Far shadows disappear or soften; more visible shadow transitions.
3. Use simpler shadow meshes (a mesh's shadow-only LOD, or a low-detail proxy with cast_shadow set to shadows only). Trade-off: Shadows may not match the mesh exactly up close.
4. Lower the shadow atlas and map sizes or the filter quality, perhaps per quality setting. Trade-off: Blurrier or more aliased shadow edges.
5. Bake lighting for static lights (LightmapGI) and keep real-time shadows for what moves. Trade-off: Baking time, and baked light does not change at run time.

## Documentation

- [3D lights and shadows](https://docs.godotengine.org/en/stable/tutorials/3d/lights_and_shadows.html)
- [Optimising 3D performance](https://docs.godotengine.org/en/stable/tutorials/performance/optimizing_3d_performance.html)
- [GPU optimisation](https://docs.godotengine.org/en/stable/tutorials/performance/gpu_optimization.html)
- [Using Lightmap global illumination](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/using_lightmap_gi.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
gpu <= budget.gpu_ms * 0.9 for 5s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **GPU-SHADOW-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when GPU-SHADOW-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows GPU-SHADOW-001 no longer raised, or verified, and the figures before and after are reported.
