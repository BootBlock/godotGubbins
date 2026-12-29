## A scene that a window draws, and what each condition does to the window while the run has begun: it is minimised, or the
## game sets the vertical sync or a frame cap. `tools/benchmark_window_check.py` runs it.
extends Node

const CHANGE_AT := 5
const BOXES := 100

var _mode := ""
var _frame := 0
var _world := Node3D.new()


func start(_tree: SceneTree, _run: GubbinsBenchmarkRun, options: Dictionary) -> Dictionary:
	_mode = options.get("mode", "")
	add_child(_world)
	var camera := Camera3D.new()
	camera.position.z = 20.0
	add_child(camera)
	for index in BOXES:
		var box := MeshInstance3D.new()
		box.mesh = BoxMesh.new()
		box.position = Vector3(index % 10 - 5, floorf(index / 10.0) - 5.0, 0.0)
		_world.add_child(box)
	return {"card": RenderingServer.get_video_adapter_name()}


func _process(_delta: float) -> void:
	_frame += 1
	# With nothing new to show, the engine draws no frame in some modes.
	_world.rotate_y(0.01)
	if _frame != CHANGE_AT:
		return
	match _mode:
		"minimised":
			DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_MINIMIZED)
		"synced":
			DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_ENABLED)
		"capped":
			Engine.max_fps = 60
