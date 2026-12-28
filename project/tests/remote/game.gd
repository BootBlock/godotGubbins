## A small game for tools/remote_check.py, which asks it over the link. It prints what it sees of the link, plants the
## messages that the check looks for, and then runs until the check makes the file <signals>.sleep (the main thread
## sleeps once) or <signals>.quit.
## Run: godot --headless --path project --script res://tests/remote/game.gd -- --signals=<path> [--sleep-ms=<count>]
extends SceneTree

var _signals := ""
var _sleep_ms := 0
var _thread := Thread.new()


func _initialize() -> void:
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--signals="):
			_signals = argument.trim_prefix("--signals=")
		elif argument.begins_with("--sleep-ms="):
			_sleep_ms = argument.trim_prefix("--sleep-ms=").to_int()
	var scene := Node.new()
	scene.name = "Harbour"
	root.add_child(scene)
	current_scene = scene
	print("planted output of ", OS.get_environment("USERNAME" if OS.get_name() == "Windows" else "USER"))
	push_warning("planted warning")
	_plant_script_error([])
	_thread.start(func() -> void: push_error("planted in a thread"))
	_thread.wait_to_finish()
	print("READY ", JSON.stringify({
		"process_id": OS.get_process_id(),
		"open": GubbinsRemote.is_open(),
		"id": GubbinsRemote.get_session_id(),
		"listener": GubbinsRemote.has_log_listener(),
		"asked": OS.has_environment("GUBBINS_PITWALL"),
	}))


func _process(_delta: float) -> bool:
	if _sleep_ms > 0 and FileAccess.file_exists(_signals + ".sleep"):
		OS.delay_msec(_sleep_ms)
		_sleep_ms = 0
	return FileAccess.file_exists(_signals + ".quit")


func _plant_script_error(empty: Array) -> void:
	print(empty[3])
