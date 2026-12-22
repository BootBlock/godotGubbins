# Fix a performance problem in this Godot project: The GPU spends its time on pixels: overdraw, transparency or costly shading

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **GPU-FILL-001** (version 1, warning, area gpu): The GPU spends its time on pixels: overdraw, transparency or costly shading. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: GPU: 16.0 of 16.7 ms
- Cost: 4.00 ms a frame over its budget
- The rule fires when: `gpu > budget.gpu_ms and primitives < budget.primitives / 4 and draw_calls < budget.draw_calls / 4 and sdfgi == 0 and volumetric_fog == 0 and ssil == 0 and voxel_gi == 0 for 3s`

| Metric | Value | How it was read |
|---|---|---|
| `gpu` | 16.00 ms | sampled 4 times a second, meaned over the window |
| `render_pixels` | 2,073,600 | at the window's end |
| `draw_calls` | 300 | at the window's end |
| `primitives` | 100,000 | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/overdraw.tscn`
- Node: `/root/Overdraw`

The developer will attach the evidence bundle `GPU-FILL-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The GPU takes longer than its budget while the geometry is well under its budgets: the time goes on pixels. That is overdraw (pixels shaded many times, mostly by transparent surfaces and particles), costly fragment shaders, screen-space effects, or simply the resolution. The engine gives no time per pass, so this rule cannot tell which: the first checks do.

## Likely causes

- Many large transparent surfaces or particles overlapping on screen (smoke, foliage cards, UI layers over the 3D view).
- Fragment shaders that do a lot per pixel (many texture reads, loops, noise).
- Screen-space effects on at a high quality: SSAO, SSR, glow, depth of field, screen-space antialiasing.
- Rendering at a high resolution, or a 3D scale above 1.

## Check first

1. Switch the viewport's debug draw to Overdraw (the editor viewport's Display menu) and look for bright areas.
2. Lower the 3D resolution scale (rendering/scaling_3d/scale) for a test: if the GPU time falls in step, the cost is per pixel.
3. Turn the environment's screen-space effects off one at a time and watch the GPU time.

## Fixes and their trade-offs

1. Reduce transparent overdraw: smaller or fewer particles, alpha scissor or alpha hash instead of blending for foliage, and depth pre-pass where it applies. Trade-off: Hard edges or dithering instead of smooth blending.
2. Render the 3D view at a lower resolution with FSR or another scaler (rendering/scaling_3d), at least on weaker hardware. Trade-off: A softer image.
3. Lower or turn off the costliest screen-space effects, or offer them as quality settings. Trade-off: Less ambient occlusion, reflections or bloom.
4. Simplify costly fragment shaders: fewer texture reads, work moved to the vertex shader or baked into textures. Trade-off: Less detail, and more textures to author.

## Documentation

- [GPU optimisation](https://docs.godotengine.org/en/stable/tutorials/performance/gpu_optimization.html)
- [Optimising 3D performance](https://docs.godotengine.org/en/stable/tutorials/performance/optimizing_3d_performance.html)
- [Resolution scaling](https://docs.godotengine.org/en/stable/tutorials/3d/resolution_scaling.html)
- [3D rendering limitations](https://docs.godotengine.org/en/stable/tutorials/3d/3d_rendering_limitations.html)
- [Performance](https://docs.godotengine.org/en/stable/tutorials/performance/index.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
gpu <= budget.gpu_ms * 0.9 for 5s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **GPU-FILL-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when GPU-FILL-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows GPU-FILL-001 no longer raised, or verified, and the figures before and after are reported.
