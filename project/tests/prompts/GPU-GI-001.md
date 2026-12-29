# Fix a performance problem in this Godot project: Global illumination and volumetrics cost more than this GPU can give

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **GPU-GI-001** (version 1, warning, area gpu): Global illumination and volumetrics cost more than this GPU can give. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: GPU: 16.0 of 16.7 ms
- Cost: 4.00 ms a frame over its budget
- The rule fires when: `gpu > budget.gpu_ms and (sdfgi == 1 or volumetric_fog == 1 or ssil == 1 or voxel_gi > 0) for 3s`

| Metric | Value | How it was read |
|---|---|---|
| `gpu` | 16.00 ms | sampled 4 times a second, meaned over the window |
| `sdfgi` | on | at the window's end |
| `volumetric_fog` | off | at the window's end |
| `ssil` | off | at the window's end |
| `voxel_gi` | 0 | at the window's end |
| `gpu_integrated` | no | at the window's end |
| `render_pixels` | 2,073,600 | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/global_illumination.tscn`
- Node: `/root/GlobalIllumination`

The developer will attach the evidence bundle `GPU-GI-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The GPU takes longer than its budget with SDFGI, VoxelGI, SSIL or volumetric fog on. These are Forward+'s costliest effects; Godot's documentation advises against them on low-end and integrated GPUs, and on such hardware they can take most of the frame on their own.

## Likely causes

- SDFGI on with many cascades or a high probe ray count, or updating every frame.
- A VoxelGI with a high subdivision, or several overlapping.
- Volumetric fog at a high size and depth, or with many lights affecting it.
- SSIL at a high quality or at full resolution.
- An integrated or low-end GPU (the godotGubbins figure gpu_integrated).

## Check first

1. Turn each of SDFGI, VoxelGI, SSIL and volumetric fog off in turn and watch the GPU time.
2. Check the quality settings each uses (rendering/global_illumination and rendering/environment in the Project Settings).
3. Check whether the machine's GPU is integrated, and whether the game offers a lower quality preset for it.

## Fixes and their trade-offs

1. Offer quality presets that turn these effects off or down on weaker hardware, and choose a default from the GPU. Trade-off: Lighting differs between presets; art must look acceptable without them.
2. Bake static lighting with LightmapGI instead of SDFGI or VoxelGI where the scene does not change. Trade-off: Baking time, no dynamic indirect light, and lightmap memory.
3. Lower the effects' quality: fewer SDFGI cascades and probe rays, half-resolution GI, a lower VoxelGI subdivision, a smaller volumetric fog volume. Trade-off: Coarser, noisier or lagging indirect light and fog.
4. Use the Mobile renderer for low-end targets, which leaves these effects out. Trade-off: A different feature set and look; some effects must be redone.

## Documentation

- [Introduction to global illumination](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/introduction_to_global_illumination.html)
- [Using SDFGI](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/using_sdfgi.html)
- [Using VoxelGI](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/using_voxel_gi.html)
- [Volumetric fog and fog volumes](https://docs.godotengine.org/en/stable/tutorials/3d/volumetric_fog.html)
- [Overview of renderers](https://docs.godotengine.org/en/stable/tutorials/rendering/renderers.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
gpu <= budget.gpu_ms * 0.9 for 5s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **GPU-GI-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when GPU-GI-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows GPU-GI-001 no longer raised, or verified, and the figures before and after are reported.
