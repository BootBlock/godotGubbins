# Fix a performance problem in this Godot project: Pipelines compile while frames draw, and the frames hitch

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **GPU-COMPILE-001** (version 1, warning, area gpu): Pipelines compile while frames draw, and the frames hitch. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Held by VSync at 60 FPS
- Cost: 23.33 ms a frame over its budget
- The rule fires when: `slope(compiles_draw, 1s) > 0 for 2s`

| Metric | Value | How it was read |
|---|---|---|
| `compiles_draw` | 16 | at the window's end |
| `compiles_specialisation` | 30 | at the window's end |
| `frame.worst` | 40.00 ms | over the last 1,200 frames, at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/pipeline_compiles.tscn`
- Node: `/root/PipelineCompiles`

The developer will attach the evidence bundle `GPU-COMPILE-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The renderer compiled rendering pipelines while frames were drawing, in two windows in a row. A pipeline compiles the first time a material, a mesh's surface format, a light setup or a rendering feature is first drawn in a combination not seen before, and the frame that compiles it stalls: a hitch the first time something appears.

## Likely causes

- Materials, effects or particles appear for the first time during play (an explosion, a new area, a weapon's first shot).
- Ubershaders cannot cover the case: a specialisation (a light count, shadows, a feature switched on) appears for the first time.
- Many unique materials or shaders where a few shared ones with parameters would do.
- A scene loaded during play brings new materials that were never drawn at load time.

## Check first

1. Watch the Monitors tab's pipeline compilation counters (Draw, Specialisation) while reproducing the hitch: which rise at the moment it happens?
2. Note what appears on screen for the first time at that moment.
3. Check the Project Settings under rendering/shaders: whether the shader cache is on, and whether ubershaders are in use.

## Fixes and their trade-offs

1. Show what will appear before play starts: draw each material, effect and particle once during a loading screen (off camera or behind it), so its pipelines compile there. Trade-off: Longer loading, and the list of what to warm must be kept up to date as content changes.
2. Share materials: use fewer shaders with parameters (and per-instance uniforms) instead of many unique ones. Trade-off: Less freedom per object; a shared shader with many branches can cost more per pixel.
3. Keep the shader cache on, so a pipeline compiled on one run is loaded on the next. Trade-off: The first run on each machine and driver still compiles; the cache uses disk space.
4. Load scenes before they are needed (ResourceLoader.load_threaded_request) and warm their materials at that time. Trade-off: More memory held while the scene waits to be used.

## Documentation

- [Reducing stutter from shader (pipeline) compilations](https://docs.godotengine.org/en/stable/tutorials/performance/pipeline_compilations.html)
- [Performance](https://docs.godotengine.org/en/stable/tutorials/performance/index.html)
- [GPU optimisation](https://docs.godotengine.org/en/stable/tutorials/performance/gpu_optimization.html)
- [Background loading](https://docs.godotengine.org/en/stable/tutorials/io/background_loading.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
slope(compiles_draw, 1s) == 0 for 10s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **GPU-COMPILE-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when GPU-COMPILE-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows GPU-COMPILE-001 no longer raised, or verified, and the figures before and after are reported.
