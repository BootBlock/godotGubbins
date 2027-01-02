# Find the slow pass on the GPU

A pass is one step in which the GPU draws a frame, such as shadows or transparent objects. This needs a window and the Forward+ or
Mobile renderer. Ask the user before you open a window on their screen.
On Windows, a window on a desktop that no screen shows also draws and gives GPU times. The function `run` of
[hidden_desktop.py](https://github.com/BootBlock/godotGubbins/blob/main/tools/hidden_desktop.py) starts a program there. It needs
`time_limit.py` from the same folder. It never stops the program, so your script must end the game.

```gdscript res://gpu_passes.gd
extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	change_scene_to_file(OS.get_cmdline_user_args()[0])
	var run: GubbinsGpuPassRun = GubbinsGpuPasses.record(300, 60)
	var result: GubbinsGpuPassResult = await run.finished
	if result.is_available():
		for one: Dictionary in result.get_passes():
			print(one.path, ": median ", one.median_ms, " ms, p99 ", one.p99_ms, " ms, worst ", one.worst_ms, " ms")
	else:
		print("Not measured: ", result.get_reason())
	quit()
```

Start it with `--gpu-profile`, so that the engine marks its own passes. Without that argument you get only passes that the game marks:

```
godot --gpu-profile --path . --script res://gpu_passes.gd -- res://level.tscn
```

Without a window, the script says why there is nothing to read:

```console
$ godot --headless --path . --script res://gpu_passes.gd -- res://broken/coin_field.tscn
Not measured: This renderer gives no GPU timestamps. Use the Forward+ or the Mobile renderer in a window.
```

## Read the result

`result.to_json()` has every sample. Start with the largest median. These
passes point to a cause:

- **Shadows:** fewer lights with shadows, a shorter shadow distance, or a smaller shadow map.
- **Transparent:** overdraw. Large particles and sheets of glass that cover each other cost the most.
- **A pass of the game itself:** its shader, or its size in pixels.

Then [prove](prove.md) the change with `--windowed-runs` and `renderer_passes = true` in the benchmark.

## Mark a pass of the game

Write two timestamps on the render thread, around the pass:

```gdscript
var device := RenderingServer.get_rendering_device()
device.capture_timestamp("water/blur|begin")
# ... the compute list or the draw list ...
device.capture_timestamp("water/blur|end")
```

A rule and a benchmark can read it as `gpu_pass.water/blur`.
