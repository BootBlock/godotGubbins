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
files: ["capture-20261229-183542.csv", "capture-20261229-183542.json", "capture-20261229-183542.trace.json"]
folder: <user folder>/gubbins/captures
frames: 288
frame: mean 6.90 ms, worst 7.13 ms
work: mean 0.68 ms, worst 1.24 ms
physics: mean 0.02 ms, worst 0.13 ms
process: mean 0.66 ms, worst 1.20 ms
draw: mean 0.00 ms, worst 0.00 ms
scope props.turn: ran in 288 of 288 frames: mean 0.28 ms, worst 0.67 ms, 115200 calls.
long frame at 1.26 s: work 1.24 ms of 6.96 ms, physics 0.05, process 1.20, draw 0.00, scope props.turn 0.59
long frame at 1.68 s: work 1.09 ms of 6.96 ms, physics 0.05, process 1.04, draw 0.00, scope props.turn 0.39
long frame at 0.32 s: work 1.06 ms of 6.84 ms, physics 0.00, process 1.06, draw 0.00, scope props.turn 0.44
```

The time of a scope is over the frames that ran it, and it has the scopes inside it too. The three
longest frames are those with the most work, or with the most time over the usual frame. If they come at equal distances, look for a timer.

One long frame can come from another program on the computer. Record twice: what the game does comes again in the same scope.

- **`.csv`** has one line for each frame.
- **`.json`** has the frames, the counters and each run of each scope.
- **`.trace.json`** opens in [Perfetto](https://ui.perfetto.dev/), for the user to look at.

Read a file with a script of yours. It is long, so do not print it whole.

## If a figure is missing

- **No scopes in the list:** the code did not run, or `gubbins/modules/capture/enabled` is off.
- **A scope has too much time:** `end` is missing on one way out. `GubbinsScope.get_faults()` counts these.
- **The files do not come:** `write` works on other threads. Wait for its signal `written` before `quit`.
