# Share a hot path of this Godot project among worker threads

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-SCRIPT-001** (warning, area cpu): Scripts and nodes take longer than their budget. It then measured the hot path behind it and advises this rewrite. Share the loop among the engine's worker threads, keep the script's public API, and show by measurement what it gained.

- Hot path: balls.bounce (res://advisor/worker_thread/worker_thread.gd, lines 29 to 41)
- Advice: Share the loop among worker threads. Its 3,000 turns are proven not to depend on each other, and its time grows in line with them. So the engine's worker threads can share them.
- Strength: maybe
- Confidence: 50 %
- Expected gain: Not yet measured: the calibration pairs are not timed on this platform.

The advice rests on measurements and on a proof from the script and the engine's own types: each turn of the loop reads and writes only its own elements, and calls nothing with another effect. The proof sees this script only. Search the project for other readers and writers before you start. If the code shows that the advice is wrong, stop, say why, and change nothing.

## The hot path

```gdscript
	GubbinsScope.begin(&"balls.bounce")
	GubbinsScope.elements(count)
	for i in count:
		var point := _points[i]
		var velocity := _speeds[i]
		velocity.y -= 9.8 * delta
		point += velocity * delta
		if point.y < FLOOR:
			point.y = FLOOR
			velocity.y = absf(velocity.y) * 0.9
		_points[i] = point
		_speeds[i] = velocity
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
| `hot.elements` | 3,000 |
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
| `static.arithmetic_share` | 85.7 % |
| `static.branch_share` | 14.3 % |
| `static.cpu_reads_result` | 1 |
| `static.allocations_in_loop` | 0 |
| `static.node_per_element` | 0 |
| `static.unread_calls` | 0 |
| `static.loops` | 1 |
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

- Scene: `res://advisor/worker_thread/worker_thread.tscn`
- Node: `/root/WorkerThread`

The developer will attach the evidence bundle `CPU-SCRIPT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

Where the evidence comes from:

- Figures given for balls.bounce, not measured by the advisor.
- A reading of res://advisor/worker_thread/worker_thread.gd, lines 29 to 41, and of the functions of that script that they call, less the cost scopes inside it.
- The editor's script profiler is not reachable from an editor plugin in Godot 4.8, so this advice does not use it.

## Why not another rewrite

- C++ in a GDExtension: It fits, but ranks after Share the loop among worker threads.
- A compute shader: Nothing proves that its turns can run in any order and that only the drawing gets the result, or there are too few of them.
- A vertex shader: Nothing proves that each value comes only from the instance's number and from values that all share, or there are too few instances.
- A fragment shader: Nothing proves that it fills a whole image that is only drawn, each pixel by itself, or the image is too small.

## What this rewrite costs

1. Give parts of the loop to a group task of the WorkerThreadPool, and wait for it on the same frame. Trade-off: Each task costs time to start, so a short loop becomes slower.
2. Start the work early in the frame, and take the result late. Trade-off: No code may use the arrays in between.
3. Keep nodes and most engine objects out of the tasks. Trade-off: Code that needs them must stay on the main thread.
4. Keep the loop on one thread for few elements. Trade-off: Two ways to run the loop must be tested.

## 1. Measure first

Do this before you change any code.

1. Run the scene above with godotGubbins' Capture and Diagnose modules on (the Project Settings `gubbins/modules/capture/enabled` and `gubbins/modules/diagnose/enabled`).
2. Record a capture of the hot path at work: `GubbinsCapture.start()`, the same actions for the same time, `stop()`, then `GubbinsCaptureWriter.write(capture)`.
3. Write down the time and the calls a frame of the hot path's scope. Keep the capture: the last step repeats it.

If the hot path is in no `GubbinsScope`, put one around it first, and keep it under the same name.

## 2. Do less work first

Do these steps in this order, before the rewrite. Measure again after each one. If the finding is gone, stop there and report it: the rewrite is then not needed. If no step is listed, go on.

## 3. Share the loop

1. Move the loop's body into a function that takes the number of a part and runs the turns of that part. Do not make one task for each turn: a call costs more than a short turn. Start with about four parts for each processor core, and measure other numbers.
2. Resize each output array on the main thread, before the tasks start. Then write one element of it there, so that no task has to copy storage that something else shares.
3. Start the parts with `WorkerThreadPool.add_group_task(_run_part, parts)`. Wait with `WorkerThreadPool.wait_for_group_task_completion(id)` on the same frame, before any code uses the result. Wait for each group once, also when the node leaves the tree.
4. Copy each value that all turns share into a member before the start, and do not change it until the wait is over.
5. Use no node, no scene tree and no signal in a task. Add no element to an array there, and remove none.
6. Keep the loop on the main thread below a number of elements. Find that number by measurement.

Leave the scope around the start and the wait, on the main thread. Its time is then what the frame still pays.

Documentation: [Using multiple threads](https://docs.godotengine.org/en/stable/tutorials/performance/using_multiple_threads.html), [Thread-safe APIs](https://docs.godotengine.org/en/stable/tutorials/performance/thread_safe_apis.html).

## 4. Keep the public API

Code, scenes and saved data outside this script rely on it. Keep every name, type, default value, signal and exported property:

```gdscript
var highest: float
func add_camera(at: Vector3, target: Vector3) -> Camera3D
func hold_frame_rate(frames_per_second: int) -> void
func interpolate_physics(on: bool) -> void
func cause_each(per_second: float, cause: Callable) -> void
func budget(figure: StringName, fallback: float) -> float
```

## 5. Check that it behaves the same

Run the old and the new loop on the same fixed inputs. The results must be equal, bit for bit: the same code runs on the same numbers. Test no element, one element, fewer elements than parts, and many elements. Repeat the test many times, because a race does not show on each run.

## 6. Keep a way back

- Each export has threads: a web export without thread support runs the tasks on the main thread.
- Test on a computer with few cores.
- Keep the old loop, chosen in one place.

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

- The loop runs in parts on worker threads, and one line goes back to the old loop.
- The comparison of step 5 passes on each platform that you could run. The others are named.
- The numbers before and after are reported, taken the same way.
- CPU-SCRIPT-001 is no longer raised, or is marked verified. If it still is, say what the remaining cost is.
