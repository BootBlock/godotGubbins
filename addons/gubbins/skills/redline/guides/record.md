# Time your own code, and record a scene

A **cost scope** times a block. Put one around each system that you suspect:

```gdscript
func _process(delta: float) -> void:
	GubbinsScope.begin(&"enemies.think")
	_think(delta)
	GubbinsScope.end()
```

Each `begin` needs its `end` on every way out of the function, also before an early `return`. Scopes can be nested, and work on any
thread. For C++, include `addons/gubbins/include/gubbins_scope.hpp`. In C#, call them by name, which was not tried yet:
`ClassDB.ClassCallStatic("GubbinsScope", "begin", "enemies.think")`, and `"end"`.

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
	var capture := GubbinsCapture.new()
	capture.start()
	await create_timer(float(arguments[1])).timeout
	capture.stop()
	var writer := GubbinsCaptureWriter.new()
	writer.write(capture)
	var written: Array = await writer.written
	print("files: ", written[0])
	print("folder: ", ProjectSettings.globalize_path("user://gubbins/captures"))
	print("frames: ", capture.get_frame_count())
	for file: String in written[0]:
		if file.ends_with(".json") and not file.ends_with(".trace.json"):
			_print_times(JSON.parse_string(FileAccess.get_file_as_string("user://gubbins/captures/" + file)), capture)
	quit()


func _print_times(recorded: Dictionary, capture: GubbinsCapture) -> void:
	for part: String in ["frame", "work", "physics", "process", "draw"]:
		var times: Array = recorded["frames"].map(func(frame: Dictionary) -> float: return frame[part + "_ms"])
		print("%s: mean %.2f ms, worst %.2f ms" % [part, _sum(times) / times.size(), times.max()])
	for scope: String in recorded["scopes"]:
		var times: Array = recorded["frames"].map(
				func(frame: Dictionary) -> float: return frame["scopes"].get(scope, {"ms": 0.0})["ms"])
		print("scope %s: mean %.2f ms, worst %.2f ms, %.1f calls a frame" % [scope, _sum(times) / times.size(), times.max(),
				capture.get_scope_calls(scope) / float(times.size())])


func _sum(times: Array) -> float:
	return times.reduce(func(sum: float, time: float) -> float: return sum + time, 0.0)
```

```console
$ godot --headless --path . --script res://record_scene.gd -- res://advisor/do_less_work/do_less_work.tscn 2
files: ["capture-20261229-155836.csv", "capture-20261229-155836.json", "capture-20261229-155836.trace.json"]
folder: <user folder>/gubbins/captures
frames: 288
frame: mean 6.90 ms, worst 7.11 ms
work: mean 0.64 ms, worst 1.19 ms
physics: mean 0.02 ms, worst 0.11 ms
process: mean 0.62 ms, worst 1.19 ms
draw: mean 0.00 ms, worst 0.00 ms
scope props.turn: mean 0.26 ms, worst 0.50 ms, 400.0 calls a frame
```

The means are over all frames of the recording. A capture stops by itself after 3,600 frames, which can be less than half a minute:
raise `capture.max_frames` for a longer one. The time of a scope has the scopes inside it too.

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

It judges no frame before it has seen 120. If the counter `compiles_draw` changed, the engine made a pipeline while the player waited.
If the largest part is `wait`, the time is not in `_process`, `_physics_process` or the draw. Look at what runs on an input, such as
`_unhandled_input`, and at loads that hold the main thread.

## If a figure is missing

- **No scopes in the list:** the code did not run, or `gubbins/modules/capture/enabled` is off.
- **A scope has too much time:** `end` is missing on one way out. `GubbinsScope.get_faults()` counts these.
- **The files do not come:** `write` works on other threads. Wait for its signal `written` before `quit`.
