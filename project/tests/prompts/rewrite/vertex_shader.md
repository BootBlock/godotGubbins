# Move a hot path of this Godot project to a vertex shader

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-SCRIPT-001** (warning, area cpu): Scripts and nodes take longer than their budget. It then measured the hot path behind it and advises this rewrite. Work out the instances in the vertex shader that draws them. Keep the script's public API, and show by measurement what it gained.

- Hot path: reeds.sway (res://advisor/vertex_shader/vertex_shader.gd, lines 34 to 49)
- Advice: A vertex shader. Each value of its 2,000 instances is proven to come only from the instance's number and from values that all of them share. So a vertex shader can work it out as it draws.
- Strength: maybe
- Confidence: 65 %
- Expected gain: Not yet measured: the calibration pairs are not timed on this platform.

The advice rests on measurements and on a proof from the script and the engine's own types: each value of an instance comes only from its number and from values that all instances share, and in this function only the drawing gets the buffer. The proof sees this script only. Search the project for other readers and writers before you start. If the code shows that the advice is wrong, stop, say why, and change nothing.

## The hot path

```gdscript
	GubbinsScope.begin(&"reeds.sway")
	GubbinsScope.elements(count)
	var time := Time.get_ticks_msec() * 0.001
	var out := PackedFloat32Array()
	out.resize(count * STRIDE)
	for i in count:
		var lean := sin(time + i * 0.1) * 0.3
		out[i * STRIDE] = 1.0
		out[i * STRIDE + 1] = lean
		out[i * STRIDE + 3] = i % 50 - 25.0
		out[i * STRIDE + 5] = 1.0
		out[i * STRIDE + 7] = row * 2.0
		out[i * STRIDE + 10] = 1.0
		out[i * STRIDE + 11] = floorf(i / 50.0) + lean
	field.buffer = out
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
| `hot.elements` | 2,000 |
| `hot.scaling` | 1.00 |
| `hot.share_of_process` | 80.0 % |

| Figure | Value |
|---|---|
| `static.untyped_in_loop` | 0 |
| `static.variant_containers` | 0 |
| `static.string_building` | 0 |
| `static.engine_calls_in_loop` | 0 |
| `static.engine_call_share` | 0.0 % |
| `static.node_lookups` | 0 |
| `static.nested_same` | 0 |
| `static.time_stepped` | 0 |
| `static.arithmetic_share` | 95.7 % |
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

- Scene: `res://advisor/vertex_shader/vertex_shader.tscn`
- Node: `/root/VertexShader`

The developer will attach the evidence bundle `CPU-SCRIPT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

Where the evidence comes from:

- Figures given for reeds.sway, not measured by the advisor.
- A reading of res://advisor/vertex_shader/vertex_shader.gd, lines 34 to 49, and of the functions of that script that they call, less the cost scopes inside it.
- The editor's script profiler is not reachable from an editor plugin in Godot 4.8, so this advice does not use it.

## Why not another rewrite

- C++ in a GDExtension: It fits, but ranks after A vertex shader.
- Share the loop among worker threads: It fits, but ranks after A vertex shader.
- A compute shader: Nothing proves that its turns can run in any order and that only the drawing gets the result, or there are too few of them.
- A fragment shader: Nothing proves that it fills a whole image that is only drawn, each pixel by itself, or the image is too small.

## What this rewrite costs

1. Move the function into vertex(), with INSTANCE_ID as the number of the turn. Trade-off: A shader works with 32-bit floats, so large times and places lose precision.
2. Give the shared values as uniforms, once a frame. Trade-off: Each material that uses the shader needs them.
3. Set a custom AABB on the node that draws the instances. Trade-off: A box that is too large is drawn when nothing of it is in view.
4. Check the picture with temporal antialiasing. Trade-off: The engine makes motion vectors from the places it knows, so motion in a shader can leave trails.

## 1. Measure first

Do this before you change any code.

1. Run the scene above with godotGubbins' Capture and Diagnose modules on (the Project Settings `gubbins/modules/capture/enabled` and `gubbins/modules/diagnose/enabled`).
2. Record a capture of the hot path at work: `GubbinsCapture.start()`, the same actions for the same time, `stop()`, then `GubbinsCaptureWriter.write(capture)`.
3. Write down the time and the calls a frame of the hot path's scope. Keep the capture: the last step repeats it.

If the hot path is in no `GubbinsScope`, put one around it first, and keep it under the same name.

## 2. Do less work first

Do these steps in this order, before the rewrite. Measure again after each one. If the finding is gone, stop there and report it: the rewrite is then not needed. If no step is listed, go on.

## 3. Write the vertex shader

1. Take the material that the instances use now. If it is a `StandardMaterial3D`, convert it to a `ShaderMaterial`, so that the look stays.
2. Write the function of the loop in `vertex()`. `INSTANCE_ID` is the number of the turn. Each value that all turns share becomes a uniform.
3. Fill the MultiMesh once, with an identity transform for each instance. Then apply the instance's transform to `VERTEX` in the shader, and its rotation to `NORMAL` and `TANGENT`.
4. Set the uniforms once a frame, with `set_shader_parameter`. Send the script's own clock as a uniform: `TIME` starts again after an hour, and does not follow a clock of the game. Keep the number small, for example by the length of one cycle, because a shader has 32-bit floats.
5. Delete the loop and the buffer from the script.
6. Set `custom_aabb` on the node, around every place that the instances can reach. The engine does not see where the shader puts them.

The proof does not check that the loop writes each element of the buffer. One that it leaves out is 0, or the value that `fill` gave it: keep that value in the shader.

Documentation: [Spatial shaders](https://docs.godotengine.org/en/stable/tutorials/shaders/shader_reference/spatial_shader.html), [Animating thousands of fish](https://docs.godotengine.org/en/stable/tutorials/performance/vertex_animation/animating_thousands_of_fish.html).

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

Take a picture of the old and of the new version at the same fixed times, from the same camera, and compare them. Test the first and the last instance, a short and a long time, and a camera from which only the edge of the group is in view. Look at the shadows too: `vertex()` runs for them as well.

## 6. Keep a way back

- Run the game in each renderer that it ships with.
- With temporal antialiasing on, look for trails behind the instances.
- Keep the old loop until the pictures agree, chosen in one place.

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

- The script fills no buffer on a frame, and one line goes back to the old loop.
- The comparison of step 5 passes on each platform that you could run. The others are named.
- The numbers before and after are reported, taken the same way.
- CPU-SCRIPT-001 is no longer raised, or is marked verified. If it still is, say what the remaining cost is.
