# Fix a performance problem in this Godot project: The game uses more video memory than the system gives it

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **MEM-VIDEO-001** (version 1, critical, area memory): The game uses more video memory than the system gives it. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

- Bound by: Video memory 116% full
- Cost: not measured
- The rule fires when: `counter.video_memory_used > counter.video_memory_budget for 5s`

| Metric | Value | How it was read |
|---|---|---|
| `counter.video_memory_used` | 7.54 GiB | at the window's end |
| `counter.video_memory_budget` | 6.52 GiB | at the window's end |
| `counter.video_memory_total` | 7.45 GiB | at the window's end |
| `texture_memory` | 1.40 GiB | at the window's end |
| `buffer_memory` | 381.47 MiB | at the window's end |

## Where the game ran

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

## Where it happened

- Scene: `res://diagnose/clean.tscn`
- Node: `/root/Clean`

The developer will attach the evidence bundle `MEM-VIDEO-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

## What the finding means

The game held more video memory than the system lets it use now. The system then keeps a part of it in the RAM, and the graphics card must fetch it in each frame that needs it. A game feels that as long and irregular frames.

## Likely causes

- Textures that are larger than the screen can show, or that are not compressed for the graphics card.
- Render targets at a high resolution: the main view, the shadow atlas, viewports, and the buffers of effects.
- Meshes with many triangles, each with all of its detail levels.
- Another program uses the same graphics card, so the system gives the game less.

## Check first

1. Compare the textures and the buffers in the evidence: the larger one is where to begin.
2. Open the Video RAM tab in the editor's debugger. It lists the resources, the largest first.
3. Compare the budget with the card's own memory in the evidence. If the budget is much smaller, another program uses the card.

## Fixes and their trade-offs

1. Import the textures of 3D models as VRAM compressed, with mipmaps. Trade-off: A compressed texture can show blocks in smooth gradients.
2. Set a size limit in the import of large textures. Trade-off: A surface very near the camera shows less detail.
3. Lower the size of the shadow atlas, or the scale of the 3D resolution. Trade-off: Shadows or the whole picture become less sharp.

## Documentation

- [Importing images](https://docs.godotengine.org/en/stable/tutorials/assets_pipeline/importing_images.html)
- [Debugger panel (Video RAM)](https://docs.godotengine.org/en/stable/tutorials/scripting/debug/debugger_panel.html)
- [Resolution scaling](https://docs.godotengine.org/en/stable/tutorials/3d/resolution_scaling.html)

## Verify the fix

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
counter.video_memory_used <= counter.video_memory_budget * 0.9 for 10s
```

To re-measure with the suite:

1. Run the game the same way as before (the same scene, settings and machine), with godotGubbins' Diagnose module on (the Project Setting `gubbins/modules/diagnose/enabled`).
2. Before the change, reproduce the situation until **MEM-VIDEO-001** is raised, and note its cost and the measurements above.
3. After the change, run the same situation for at least as long. The fix holds when MEM-VIDEO-001 is not raised again, or, once it resolves, it is marked verified.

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
- A re-measure shows MEM-VIDEO-001 no longer raised, or verified, and the figures before and after are reported.
