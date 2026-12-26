# Fix a slow script in this Godot project

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-SCRIPT-001** (warning, area cpu): Scripts and nodes take longer than their budget. It then measured the hot path behind it and advises this rewrite. Fix the script in GDScript, keep what it does, and show by measurement what it gained. Do not move the code to another language or to the GPU.

- Hot path: units.nearest (res://advisor/script_fix/script_fix.gd, lines 33 to 48)
- Advice: Use a better algorithm. A loop runs over a list inside a loop over the same list, or the measured times of its calls grow faster than its elements. Use a grid, a sorted list or a dictionary.
- Strength: strong
- Confidence: 80 %
- Expected gain: Not estimated: measure the hot path before and after the change.

The advice rests on measurements and on a reading of the script. If the code shows that the advice is wrong, stop, say why, and change nothing.

## The hot path

```gdscript
	GubbinsScope.begin(&"units.nearest")
	GubbinsScope.elements(UNITS)
	var total = 0.0
	for unit in _names:
		var best = null
		var best_distance = INF
		for other in _names:
			if other == unit:
				continue
			var distance = _crowd.get_node(str(unit)).position.distance_to(_crowd.get_node(str(other)).position)
			if distance < best_distance:
				best = other
				best_distance = distance
		_nearest[unit] = best
		total += best_distance
	GubbinsScope.end_with(total)
```

## The evidence

Bound by: Game logic: 6.0 of 9.0 ms. Cost of the finding: 2.00 ms a frame over its budget.

| Figure | Value |
|---|---|
| `hot.ms` | 6.00 ms |
| `hot.calls` | 1.0 |
| `hot.unseen` | not measured |
| `hot.unchanged` | 0.0 % |
| `hot.elements` | 40 |
| `hot.scaling` | 2.00 |
| `hot.share_of_process` | 80.0 % |

| Figure | Value |
|---|---|
| `static.untyped_in_loop` | 19 |
| `static.variant_containers` | 0 |
| `static.string_building` | 2 |
| `static.engine_calls_in_loop` | 2 |
| `static.engine_call_share` | 25.0 % |
| `static.node_lookups` | 2 |
| `static.nested_same` | 1 |
| `static.time_stepped` | 0 |
| `static.arithmetic_share` | 0.0 % |
| `static.branch_share` | 25.0 % |
| `static.cpu_reads_result` | 1 |
| `static.allocations_in_loop` | 0 |
| `static.node_per_element` | 0 |
| `static.unread_calls` | 1 |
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

- Scene: `res://advisor/script_fix/script_fix.tscn`
- Node: `/root/ScriptFix`

The developer will attach the evidence bundle `CPU-SCRIPT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

Where the evidence comes from:

- Figures given for units.nearest, not measured by the advisor.
- A reading of res://advisor/script_fix/script_fix.gd, lines 33 to 48, and of the functions of that script that they call, less the cost scopes inside it.
- Nothing proves that the work can leave the main thread. The proof stops at line 37.
- Not read: position.distance_to (line 42). This script does not show the code that these run. Put a cost scope there to see its time.
- The editor's script profiler is not reachable from an editor plugin in Godot 4.8, so this advice does not use it.

## Why not another rewrite

- C++ in a GDExtension: Nothing that was read calls for it, but the hot path calls code that was not read.
- Share the loop among worker threads: Nothing that was read calls for it, but the hot path calls code that was not read.
- A compute shader: Nothing that was read calls for it, but the hot path calls code that was not read.
- A vertex shader: Nothing that was read calls for it, but the hot path calls code that was not read.
- A fragment shader: Nothing that was read calls for it, but the hot path calls code that was not read.

## What this rewrite costs

1. Use a better algorithm: a grid or a dictionary by place, or a sorted list, in place of a search of everything. Trade-off: The new structure must be kept up to date as the elements change.
2. Keep nodes, arrays and objects in members, and use them again. Trade-off: A kept node must be checked, or let go, when it is freed.
3. Give each variable, parameter, array and dictionary a type. Trade-off: A value of another type then gives an error, where it passed in silence before.
4. Read a value once before the loop, and hand whole packed arrays to the engine. Trade-off: The code is less direct to read.

## 1. Measure first

Do this before you change any code.

1. Run the scene above with godotGubbins' Capture and Diagnose modules on (the Project Settings `gubbins/modules/capture/enabled` and `gubbins/modules/diagnose/enabled`).
2. Record a capture of the hot path at work: `GubbinsCapture.start()`, the same actions for the same time, `stop()`, then `GubbinsCaptureWriter.write(capture)`.
3. Write down the time and the calls a frame of the hot path's scope. Keep the capture: the last step repeats it.

If the hot path is in no `GubbinsScope`, put one around it first, and keep it in the new code under the same name.

## 2. Fix the script

Do these steps in this order. Measure again after each one, and stop when the finding is gone.

1. Use a better algorithm: A loop runs over a list inside a loop over the same list, or the measured times of its calls grow faster than its elements. Use a grid, a sorted list or a dictionary.
2. Keep what it looks up: It looks nodes up in the tree at 2 places and makes new objects in a loop at 0. Look each up or make it once, and keep it.
3. Add static types: It names untyped variables at 19 places in its loops and builds untyped containers at 0. Typed code runs with fewer checks.

How to do each kind of step:

- **Add types.** Type every variable, parameter, return value and array in the hot path (`Array[Node3D]`, `PackedVector3Array`), and each loop variable. Typed code runs faster instructions. Turn on the `untyped_declaration` warning to find what is left.
- **Keep what you look up.** Read nodes, groups and resources once (`@onready`, or when they change), not in the loop. Reuse arrays and dictionaries: clear them, do not make new ones. Let go of a kept node when it is freed.
- **Make fewer engine calls.** Read a property once into a local variable before the loop. Write it once after the loop. Use a packed array method or one bulk call in place of a call for each element.
- **Use a server or a built-in node.** Draw many equal objects with one `MultiMesh`. Drive many simple bodies or instances through `PhysicsServer3D` or `RenderingServer`, and free each RID that you make.
- **Use a better algorithm.** Replace a search of every element for every element with a grid of cells, a sorted array or a dictionary. State how the work grows with the number of elements, before and after.

Documentation: [Static typing in GDScript](https://docs.godotengine.org/en/stable/tutorials/scripting/gdscript/static_typing.html), [Using servers](https://docs.godotengine.org/en/stable/tutorials/performance/using_servers.html), [Thread-safe APIs](https://docs.godotengine.org/en/stable/tutorials/performance/thread_safe_apis.html).

## 3. Keep the public API

Code, scenes and saved data outside this script rely on it. Keep every name, type, default value, signal and exported property:

```gdscript
func add_camera(at: Vector3, target: Vector3) -> Camera3D
func hold_frame_rate(frames_per_second: int) -> void
func interpolate_physics(on: bool) -> void
func cause_each(per_second: float, cause: Callable) -> void
func budget(figure: StringName, fallback: float) -> float
```

## 4. Check that it behaves the same

- Keep the old functions in a test until the end. Give the old and the new code the same inputs and compare the results: whole numbers and text exactly, floats within a small tolerance that you state.
- Test no element, one element, many elements, and equal results (two equally near neighbours, for example): a new search order can break a tie another way.

## 5. Measure again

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

- Each step is done, or is left out with the reason.
- The tests pass.
- The numbers before and after are reported, taken the same way.
- CPU-SCRIPT-001 is no longer raised, or is marked verified. If it still is, say what the remaining cost is.
