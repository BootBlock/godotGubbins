## A game that never ends by itself. With `--starts-one` it also starts another one, as a benchmark starts a run with a window,
## and prints its process. Neither draws.
extends SceneTree


func _initialize() -> void:
	if OS.get_cmdline_user_args().has("--starts-one"):
		print("started ", GubbinsChildEngine.start(ProjectSettings.globalize_path("res://"), "res://tests/endless.gd",
				PackedStringArray(), PackedStringArray(["--headless", "--xr-mode", "off"]), true))
