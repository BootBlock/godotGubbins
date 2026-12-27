# Make a hot path of this Godot project do less work

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-SCRIPT-001** (warning, area cpu): Scripts and nodes take longer than their budget. It then measured the hot path behind it and advises this rewrite. Make the hot path do less work, keep what the player sees and what other code reads, and show by measurement what it gained. Do not move the code to another language or to the GPU.

- Hot path: props.turn (res://advisor/do_less_work/do_less_work.gd, lines 41 to 44)
- Advice: Skip what is out of sight. 90.0 % of its calls that name an object are for one that is hidden, out of view or gone. Do nothing for them until they are seen again.
- Strength: strong
- Confidence: 90 %
- Expected gain: Not estimated: measure the hot path before and after the change.

The advice rests on measurements and on a reading of the script. If the code shows that the advice is wrong, stop, say why, and change nothing.

## The hot path

```gdscript
		GubbinsScope.begin_for(&"props.turn", prop)
		_angles[index] += _speeds[index] * delta
		prop.rotation.y = _angles[index]
		GubbinsScope.end_with(prop.rotation)
```

## The evidence

Bound by: Game logic: 6.0 of 9.0 ms. Cost of the finding: 2.00 ms a frame over its budget.

| Figure | Value |
|---|---|
| `hot.ms` | 6.00 ms |
| `hot.calls` | 400.0 |
| `hot.unseen` | 90.0 % |
| `hot.unchanged` | 90.0 % |
| `hot.elements` | not measured |
| `hot.scaling` | not measured |
| `hot.share_of_process` | 80.0 % |

| Figure | Value |
|---|---|
| `static.untyped_in_loop` | 0 |
| `static.variant_containers` | 0 |
| `static.string_building` | 0 |
| `static.engine_calls_in_loop` | 1 |
| `static.engine_call_share` | 33.3 % |
| `static.node_lookups` | 0 |
| `static.nested_same` | 0 |
| `static.time_stepped` | 1 |
| `static.arithmetic_share` | 66.7 % |
| `static.branch_share` | 0.0 % |
| `static.cpu_reads_result` | 0 |
| `static.allocations_in_loop` | 0 |
| `static.node_per_element` | 1 |
| `static.unread_calls` | 0 |
| `static.loops` | 0 |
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

- Scene: `res://advisor/do_less_work/do_less_work.tscn`
- Node: `/root/DoLessWork`

The developer will attach the evidence bundle `CPU-SCRIPT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

Where the evidence comes from:

- Figures given for props.turn, not measured by the advisor.
- A reading of res://advisor/do_less_work/do_less_work.gd, lines 41 to 44, and of the functions of that script that they call, less the cost scopes inside it.
- Nothing proves that the work can leave the main thread. The proof stops at line 42.
- The editor's script profiler is not reachable from an editor plugin in Godot 4.8, so this advice does not use it.

## Why not another rewrite

- C++ in a GDExtension: 90.0 % of its calls that name an object are for one out of sight. Skip those calls first, then measure again.
- Share the loop among worker threads: Nothing proves that its turns can run in any order, or there are too few of them to share.
- A compute shader: Nothing proves that its turns can run in any order and that only the drawing gets the result, or there are too few of them.
- A vertex shader: Nothing proves that each value comes only from the instance's number and from values that all share, or there are too few instances.
- A fragment shader: Nothing proves that it fills a whole image that is only drawn, each pixel by itself, or the image is too small.

## What this rewrite costs

1. Stop the work for what is out of sight: a VisibleOnScreenNotifier3D, a distance, or a list of the active objects. Trade-off: An object must catch up when it comes back into sight.
2. Keep the result, and work it out again only when a signal or a setter says that an input changed. Trade-off: A change that nobody announces leaves an old result in use.
3. Run the path a few times a second, or for a part of the objects on each frame. Trade-off: The result is late by up to that interval: wrong for input, and for motion that the player follows.
4. Work the value out from the time where it is drawn, in place of a step on every frame. Trade-off: The value cannot take in events between two draws.

## 1. Measure first

Do this before you change any code.

1. Run the scene above with godotGubbins' Capture and Diagnose modules on (the Project Settings `gubbins/modules/capture/enabled` and `gubbins/modules/diagnose/enabled`).
2. Record a capture of the hot path at work: `GubbinsCapture.start()`, the same actions for the same time, `stop()`, then `GubbinsCaptureWriter.write(capture)`.
3. Write down the time and the calls a frame of the hot path's scope. Keep the capture: the last step repeats it.

If the hot path is in no `GubbinsScope`, put one around it first, and keep it in the new code under the same name.

## 2. Do less work

Do these steps in this order. Measure again after each one, and stop when the finding is gone.

1. Skip what is out of sight: 90.0 % of its calls that name an object are for one that is hidden, out of view or gone. Do nothing for them until they are seen again.
2. Work it out from the time: It steps a variable of its own by the frame's time each time that it runs, and nothing found in this script changes that variable otherwise. Work the value out from the time instead, and only where it is drawn. Check that no animation and no other script sets it.
3. Keep the last result: 90.0 % of its calls that note a result give the same one as before. Keep the result, and work it out again only when its inputs change.

How to do each kind of step:

- **Run it less often.** Run the work on a timer, or on a slice of the objects each frame. Spread the objects over the frames, so that no one frame does them all. Choose the longest interval that the player does not notice. Keep input, and motion close to the camera, at every frame.
- **Skip what is not seen.** Use `VisibleOnScreenNotifier3D` or `VisibleOnScreenEnabler3D` (or the 2D ones), or a distance check. Bring an object up to date when it comes back into view. Do not skip work whose result the game needs out of view.
- **Work it out when it is drawn.** Where a value is a function of time, compute it from the time and a start value. Do not add to it each frame. The value is then right after any gap.
- **Keep the result.** Where the result seldom changes, keep it, and mark it as out of date where its inputs change: in the setter, or on the signal. Find every input before you do this.

Documentation: [Idle and physics processing](https://docs.godotengine.org/en/stable/tutorials/scripting/idle_and_physics_processing.html), [CPU optimisation](https://docs.godotengine.org/en/stable/tutorials/performance/cpu_optimization.html).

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

- Add a test that gives the old and the new code the same inputs over the same span of time, then compares the results other code reads. A result that now comes later may lag by the interval you chose, and by no more: test that bound.
- Test the edges: an object that enters and leaves view, one that is freed, a pause, and a change of each input that a kept result depends on.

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
- The tests pass, and any lag is stated.
- The numbers before and after are reported, taken the same way.
- CPU-SCRIPT-001 is no longer raised, or is marked verified. If it still is, say what the remaining cost is.
