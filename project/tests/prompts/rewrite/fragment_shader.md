# Move a hot path of this Godot project to a fragment shader

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-SCRIPT-001** (warning, area cpu): Scripts and nodes take longer than their budget. It then measured the hot path behind it and advises this rewrite. Work out the picture in the fragment shader that draws it. Keep the script's public API, and show by measurement what it gained.

- Hot path: sign.paint (res://advisor/fragment_shader/fragment_shader.gd, lines 28 to 36)
- Advice: A fragment shader. Each of its 9,216 pixels is proven to come only from its place and from values that all pixels share, and the image is only drawn. So a fragment shader can work it out as it draws.
- Strength: maybe
- Confidence: 65 %
- Expected gain: Not yet measured: the calibration pairs are not timed on this platform.

The advice rests on measurements and on a proof from the script and the engine's own types: each pixel comes only from its place and from values that all pixels share, the loops fill the whole image, and in this function only the drawing gets it. The proof sees this script only. Search the project for other readers and writers before you start. If the code shows that the advice is wrong, stop, say why, and change nothing.

## The hot path

```gdscript
	GubbinsScope.begin(&"sign.paint")
	GubbinsScope.elements(size * size)
	var time := Time.get_ticks_msec() * 0.001
	var image := Image.create(size, size, false, Image.FORMAT_RGBA8)
	for y in size:
		for x in size:
			image.set_pixel(x, y, Color(sin(time + x * 0.1) * 0.5 + 0.5, y * 0.01, 0.2))
	texture.update(image)
	GubbinsScope.end()
```

## The evidence

Bound by: Game logic: 6.0 of 9.0 ms. Cost of the finding: 2.00 ms a frame over its budget.

| Figure | Value |
|---|---|
| `hot.ms` | 6.00 ms |
| `hot.calls` | 1.0 |
| `hot.unseen` | not measured |
| `hot.unchanged` | not measured |
| `hot.elements` | 9,216 |
| `hot.scaling` | 1.00 |
| `hot.share_of_process` | 80.0 % |

| Figure | Value |
|---|---|
| `static.untyped_in_loop` | 0 |
| `static.variant_containers` | 0 |
| `static.string_building` | 0 |
| `static.engine_calls_in_loop` | 1 |
| `static.engine_call_share` | 12.5 % |
| `static.node_lookups` | 0 |
| `static.nested_same` | 0 |
| `static.time_stepped` | 0 |
| `static.arithmetic_share` | 75.0 % |
| `static.branch_share` | 0.0 % |
| `static.cpu_reads_result` | 0 |
| `static.allocations_in_loop` | 0 |
| `static.node_per_element` | 0 |
| `static.unread_calls` | 0 |
| `static.loops` | 2 |
| `static.recursive_functions` | 0 |

| Metric | Value | How it was read |
|---|---|---|
| `process.mean` | 6.00 ms | mean of every frame in the 1 s window |
| `process.p99` | 2.00 ms | over the last 1,200 frames, at the window's end |
| `budget.process_ms` | 4.00 ms | the game's budget |
| `nodes_processing` | 50 | at the window's end |

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

- Scene: `res://advisor/fragment_shader/fragment_shader.tscn`
- Node: `/root/FragmentShader`

The developer will attach the evidence bundle `CPU-SCRIPT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

Where the evidence comes from:

- Figures given for sign.paint, not measured by the advisor.
- A reading of res://advisor/fragment_shader/fragment_shader.gd, lines 28 to 36, and of the functions of that script that they call, less the cost scopes inside it.
- The editor's script profiler is not reachable from an editor plugin in Godot 4.8, so this advice does not use it.

## Why not another rewrite

- C++ in a GDExtension: It fits, but ranks after A fragment shader.
- Share the loop among worker threads: Nothing proves that its turns can run in any order, or there are too few of them to share.
- A compute shader: Nothing proves that its turns can run in any order and that only the drawing gets the result, or there are too few of them.
- A vertex shader: Nothing proves that each value comes only from the instance's number and from values that all share, or there are too few instances.

## What this rewrite costs

1. Work out the colour in fragment(), from UV and the size of the image. Trade-off: The cost moves to the graphics card, for each pixel that the surface covers on the screen.
2. Give the shared values as uniforms, once a frame. Trade-off: Each material that uses the shader needs them.
3. Where many materials use the picture, draw it once in a SubViewport of the size of the image. Trade-off: The viewport has a cost of its own, and its picture can be one frame late.
4. Match the filter and the colour space of the old texture. Trade-off: A wrong one changes the look.

## 1. Measure first

Do this before you change any code.

1. Run the scene above with godotGubbins' Capture and Diagnose modules on (the Project Settings `gubbins/modules/capture/enabled` and `gubbins/modules/diagnose/enabled`).
2. Record a capture of the hot path at work: `GubbinsCapture.start()`, the same actions for the same time, `stop()`, then `GubbinsCaptureWriter.write(capture)`.
3. Write down the time and the calls a frame of the hot path's scope. Keep the capture: the last step repeats it.

If the hot path is in no `GubbinsScope`, put one around it first, and keep it under the same name.

## 2. Do less work first

Do these steps in this order, before the rewrite. Measure again after each one. If the finding is gone, stop there and report it: the rewrite is then not needed. If no step is listed, go on.

## 3. Write the fragment shader

1. Find each material and node that uses the texture. For a 2D node, write a `canvas_item` shader. For a surface in 3D, write a `spatial` one.
2. Write the body of the loops in `fragment()`. The place of the pixel is `floor(UV * size)`, with the size of the old image as a uniform. The first row of the image is at the top, where `UV.y` is 0.
3. Each value that all pixels share becomes a uniform. Set it once a frame, with `set_shader_parameter`.
4. Keep the look. The `floor` gives the hard pixels of a texture with the nearest filter. If the old texture was smoothed, leave the `floor` out. If the old shader read the texture as `source_color`, convert the colour from sRGB to linear.
5. If more than one material uses the picture, or the surface covers much of the screen and the work for each pixel is long, draw the picture once in a `SubViewport` of the image's size. Give its texture to the materials.
6. Delete the loops, the image and the texture's update from the script.

Documentation: [Shading language](https://docs.godotengine.org/en/stable/tutorials/shaders/shader_reference/shading_language.html), [CanvasItem shaders](https://docs.godotengine.org/en/stable/tutorials/shaders/shader_reference/canvas_item_shader.html).

## 4. Keep the public API

Code, scenes and saved data outside this script rely on it. Keep every name, type, default value, signal and exported property:

```gdscript
func add_camera(at: Vector3, target: Vector3) -> Camera3D
func hold_frame_rate(frames_per_second: int) -> void
func interpolate_physics(on: bool) -> void
func cause_each(per_second: float, cause: Callable) -> void
func budget(figure: StringName, fallback: float) -> float
```

## 5. Check that it behaves the same

Draw the new picture into a `SubViewport` of the image's size, and compare it with the old image at the same fixed times. State the tolerance: the old image rounds each colour to its format, and a shader has 32-bit floats. Compare the four corners first: they show a picture that is turned or moved by half a pixel.

## 6. Keep a way back

- Run the game in each renderer that it ships with.
- Measure the frame time of the graphics card too: the work goes there.
- Keep the old loops until the pictures agree, chosen in one place.

## 7. Measure again

Repeat the capture of step 1: the same scene, actions, settings, machine and kind of build. Report the scope's time and calls a frame before and after, side by side.

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
process.mean <= budget.process_ms * 0.9 for 5s
```

## The before-and-after report

There is no baseline of this scene. Before you change anything, write a benchmark of it (a `GubbinsBenchmark` resource) and save a baseline:

`godot --path . --script res://addons/gubbins/benchmark/run.gd -- --benchmark=<path> --save-baseline=<name>`

After the change, run that benchmark again the same way with `--baseline=<name>` in place of `--save-baseline`, and give the table it prints. Say so where it shows no significant change.

## Constraints

- State no gain that you did not measure.
- Change only this hot path and what calls it. Report anything else you notice rather than changing it.

## Definition of done

- The script fills no image on a frame, and one line goes back to the old loops.
- The comparison of step 5 passes on each platform that you could run. The others are named.
- The numbers before and after are reported, taken the same way.
- CPU-SCRIPT-001 is no longer raised, or is marked verified. If it still is, say what the remaining cost is.
