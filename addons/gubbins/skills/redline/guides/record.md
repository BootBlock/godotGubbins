# Time your own code, and record a scene

A **cost scope** times a block. Put one around each system that you suspect:

```gdscript
func _process(delta: float) -> void:
	GubbinsScope.begin(&"enemies.think")
	_think(delta)
	GubbinsScope.end()
```

Each `begin` needs its `end` on every way out of the function, also before an early `return`. Scopes can be nested, and work on any
thread. In C# they are `GubbinsScope.Begin` and `GubbinsScope.End`. For C++, include `addons/gubbins/include/gubbins_scope.hpp`.

## Record a scene

This script records each frame of a scene, and prints where the time went:

```gdscript res://record_scene.gd
extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var arguments := OS.get_cmdline_user_args()
	change_scene_to_file(arguments[0])
	await create_timer(1.0).timeout
	var parts := {
		"frame": GubbinsSampler.PART_FRAME, "work": GubbinsSampler.PART_WORK, "physics": GubbinsSampler.PART_PHYSICS,
		"process": GubbinsSampler.PART_PROCESS, "draw": GubbinsSampler.PART_DRAW,
	}
	var sampler := GubbinsProbes.get_shared().acquire_sampler()
	var capture := GubbinsCapture.new()
	capture.start()
	await create_timer(float(arguments[1])).timeout
	capture.stop()
	for part: String in parts:
		print("%s: mean %.2f ms, worst %.2f ms" % [part, sampler.get_mean(parts[part]), sampler.get_worst(parts[part])])
	GubbinsProbes.get_shared().release_sampler()
	print("scopes: ", capture.get_scope_names())
	var writer := GubbinsCaptureWriter.new()
	writer.write(capture)
	var written: Array = await writer.written
	print("files: ", written[0])
	print("folder: ", ProjectSettings.globalize_path("user://gubbins/captures"))
	quit()
```

```console
$ godot --headless --path . --script res://record_scene.gd -- res://advisor/do_less_work/do_less_work.tscn 2
frame: mean 6.90 ms, worst 7.08 ms
work: mean 0.53 ms, worst 1.78 ms
physics: mean 0.01 ms, worst 0.07 ms
process: mean 0.51 ms, worst 1.75 ms
draw: mean 0.00 ms, worst 0.00 ms
scopes: ["props.turn"]
files: ["capture-20261229-154214.csv", "capture-20261229-154214.json", "capture-20261229-154214.trace.json"]
folder: <user folder>/gubbins/captures
```

- **`.csv`** has one line for each frame. Look here for a slow frame, and what was slow in it.
- **`.json`** has the frames, the counters and each run of each scope.
- **`.trace.json`** opens in [Perfetto](https://ui.perfetto.dev/), for the user to look at.

Read a file with a script of yours. It is long, so do not print it whole.

## Catch a hitch

A hitch is one frame that takes much longer than the others. The hitch recorder keeps the frames around it, and says what took the
time. It runs while Redline's panel or overlay is open:

```gdscript
var overlay := GubbinsOverlay.new()
layer.add_child(overlay) # a CanvasLayer
GubbinsHitchRecorder.get_shared().hitch_recorded.connect(func(hitch: GubbinsHitch) -> void:
	print(hitch.get_frame_ms(), " ms, ", hitch.get_largest_part(), ", ", hitch.get_top_scopes(), hitch.get_counter_changes()))
```

It judges no frame before it has seen 120. If a `compiles_` counter changed, the engine made a pipeline while the player waited.
If the largest part is `wait`, the time is not in your scripts.

## If a figure is missing

- **No scopes in the list:** the code did not run, or `gubbins/modules/capture/enabled` is off.
- **A scope has too much time:** `end` is missing on one way out. `GubbinsScope.get_faults()` counts these.
- **The files do not come:** `write` works on other threads. Wait for its signal `written` before `quit`.
