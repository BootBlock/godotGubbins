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

This plays a scene, records each frame, and prints where the time went. Give it the scene and the seconds. It waits 1 s before it
records, or as long as a third number says:

```console
$ godot --headless --path . --script res://addons/gubbins/tools/record_scene.gd -- res://advisor/do_less_work/do_less_work.tscn 2
files: ["capture-20261229-162545.csv", "capture-20261229-162545.json", "capture-20261229-162545.trace.json"]
folder: <user folder>/gubbins/captures
frames: 288
frame: mean 6.90 ms, worst 7.36 ms
work: mean 0.70 ms, worst 1.18 ms
physics: mean 0.02 ms, worst 0.24 ms
process: mean 0.69 ms, worst 1.14 ms
draw: mean 0.00 ms, worst 0.00 ms
scope props.turn: mean 0.29 ms, worst 0.56 ms, 400.0 calls a frame, in 288 of 288 frames, mean of those 0.29 ms
long frame at 0.75 s: work 1.18 ms of 6.95 ms, physics 0.05, process 1.14, draw 0.00, scope props.turn 0.51
long frame at 1.75 s: work 1.15 ms of 7.14 ms, physics 0.24, process 0.92, draw 0.00, scope props.turn 0.39
long frame at 0.56 s: work 1.09 ms of 6.93 ms, physics 0.03, process 1.07, draw 0.00, scope props.turn 0.51
```

The first mean of a scope is over all frames, and the last one over the frames that ran it. The time of a scope has the scopes inside
it too. The three longest frames are those with the most work, or with the most time over the usual frame. If they come at equal
distances, look for a timer.

One long frame can come from another program on the computer. Record twice: what the game does comes again in the same scope.


- **`.csv`** has one line for each frame.
- **`.json`** has the frames, the counters and each run of each scope.
- **`.trace.json`** opens in [Perfetto](https://ui.perfetto.dev/), for the user to look at.

Read a file with a script of yours. It is long, so do not print it whole.

## Catch a hitch while somebody plays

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
