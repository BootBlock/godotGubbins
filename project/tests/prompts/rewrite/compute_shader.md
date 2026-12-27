# Move a hot path of this Godot project to a compute shader

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-SCRIPT-001** (warning, area cpu): Scripts and nodes take longer than their budget. It then measured the hot path behind it and advises this rewrite. Move the loop to a compute shader that writes the buffer which the drawing reads. Keep the script's public API, and show by measurement what it gained.

- Hot path: sparks.fly (res://advisor/compute_shader/compute_shader.gd, lines 36 to 50)
- Advice: A compute shader. Its 12,000 turns are proven not to depend on each other, and only the drawing gets what they make. So the graphics card can make it, with no copy back.
- Strength: maybe
- Confidence: 55 %
- Expected gain: Not yet measured: the calibration pairs are not timed on this platform.

The advice rests on measurements and on a proof from the script and the engine's own types: no turn depends on another one, and in this function only the drawing gets the buffer. The proof sees this script only. Search the project for other readers and writers before you start. If the code shows that the advice is wrong, stop, say why, and change nothing.

## The hot path

```gdscript
	GubbinsScope.begin(&"sparks.fly")
	GubbinsScope.elements(count)
	var time := Time.get_ticks_msec() * 0.001
	var out := PackedFloat32Array()
	out.resize(count * STRIDE)
	for i in count:
		var home := _homes[i]
		out[i * STRIDE] = 1.0
		out[i * STRIDE + 3] = home.x + sin(time + home.z)
		out[i * STRIDE + 5] = 1.0
		out[i * STRIDE + 7] = home.y + cos(time + home.x)
		out[i * STRIDE + 10] = 1.0
		out[i * STRIDE + 11] = home.z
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
| `hot.elements` | 12,000 |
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
| `static.arithmetic_share` | 100.0 % |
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

- Scene: `res://advisor/compute_shader/compute_shader.tscn`
- Node: `/root/ComputeShader`

The developer will attach the evidence bundle `CPU-SCRIPT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

Where the evidence comes from:

- Figures given for sparks.fly, not measured by the advisor.
- A reading of res://advisor/compute_shader/compute_shader.gd, lines 36 to 50, and of the functions of that script that they call, less the cost scopes inside it.
- The editor's script profiler is not reachable from an editor plugin in Godot 4.8, so this advice does not use it.

## Why not another rewrite

- C++ in a GDExtension: It fits, but ranks after A compute shader.
- Share the loop among worker threads: It fits, but ranks after A compute shader.
- A vertex shader: Nothing proves that each value comes only from the instance's number and from values that all share, or there are too few instances.
- A fragment shader: Nothing proves that it fills a whole image that is only drawn, each pixel by itself, or the image is too small.

## What this rewrite costs

1. Write the buffer of the MultiMesh in a compute shader on the engine's main RenderingDevice. Trade-off: The Compatibility renderer and a headless run have no such device, so they need the script version.
2. Send the inputs that never change once, and the few that change as push constants. Trade-off: An input that changes later must be sent again.
3. Never read the result back on the same frame. Trade-off: Game logic that needs a value must work it out itself.
4. Set a custom AABB on the node that draws the instances. Trade-off: A box that is too large is drawn when nothing of it is in view.

## 1. Measure first

Do this before you change any code.

1. Run the scene above with godotGubbins' Capture and Diagnose modules on (the Project Settings `gubbins/modules/capture/enabled` and `gubbins/modules/diagnose/enabled`).
2. Record a capture of the hot path at work: `GubbinsCapture.start()`, the same actions for the same time, `stop()`, then `GubbinsCaptureWriter.write(capture)`.
3. Write down the time and the calls a frame of the hot path's scope. Keep the capture: the last step repeats it.

If the hot path is in no `GubbinsScope`, put one around it first, and keep it under the same name.

## 2. Do less work first

Do these steps in this order, before the rewrite. Measure again after each one. If the finding is gone, stop there and report it: the rewrite is then not needed. If no step is listed, go on.

## 3. Write the compute shader

1. Get the engine's own device with `RenderingServer.get_rendering_device()`. It is null in the Compatibility renderer and in a headless run: use the old loop there.
2. Write a `.glsl` file that starts with `#[compute]`. Load it, take `get_spirv()`, and make the shader and the pipeline with `shader_create_from_spirv` and `compute_pipeline_create`, once.
3. Bind the MultiMesh's own buffer as a storage buffer: `RenderingServer.multimesh_get_buffer_rd_rid(multimesh.get_rid())`. For 3D transforms an instance has 12 floats, the three rows of the matrix with the origin at the end of each row. A colour adds 4 floats, and custom data 4 more. Get the buffer again when the number of instances changes.
4. Put the arrays that the loop reads in storage buffers. Send each one again only when it changes. Give the values that all turns share as push constants, in a multiple of 16 bytes and at most 128 bytes.
5. On each frame, open a compute list, bind the pipeline and the uniform set, set the push constants, dispatch enough groups for all instances, and close the list. Check the instance's number against the count in the shader. Call neither `submit()` nor `sync()` on this device.
6. Do all work with the device on the rendering thread, with `RenderingServer.call_on_render_thread`. Free each RID that you make.
7. Set `custom_aabb` on the node: the engine does not see where the shader puts the instances.

Never read the buffer back: the processor would wait for the graphics card.

Documentation: [Using compute shaders](https://docs.godotengine.org/en/stable/tutorials/shaders/compute_shaders.html).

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

In a test only, read the shader's buffer back with `buffer_get_data`, and compare it with the old loop's on the same fixed inputs. A shader has 32-bit floats, so state the tolerance. Test one instance, a number that the group size does not divide, and many. The proof does not check that the loop writes each element. One that it leaves out is 0, or the value that `fill` gave it: write that value in the shader.

## 6. Keep a way back

- Run the game in each renderer and on each platform that it ships on. Keep the old loop where there is no device.
- Test a change of the number of instances, and leaving and entering the scene.
- Choose between the two in one place.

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

- The compute shader fills the buffer, nothing reads it back, and one line goes back to the old loop.
- The comparison of step 5 passes on each platform that you could run. The others are named.
- The numbers before and after are reported, taken the same way.
- CPU-SCRIPT-001 is no longer raised, or is marked verified. If it still is, say what the remaining cost is.
