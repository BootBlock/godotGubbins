## What every proof scene shares: a camera looking at the scene, and the engine settings a scene changes as its cause,
## put back as it leaves so the next scene (or check) starts from the project's own.
extends Node3D

var _max_fps_before := -1
var _interpolation_before := false
var _interpolation_set := false


## Adds a camera at `at`, looking at `target`, as the view's current camera.
func add_camera(at: Vector3, target: Vector3) -> Camera3D:
	var camera := Camera3D.new()
	add_child(camera)
	camera.look_at_from_position(at, target)
	camera.current = true
	return camera


## Holds the frame rate to `frames_per_second` while the scene is in the tree.
func hold_frame_rate(frames_per_second: int) -> void:
	if _max_fps_before < 0:
		_max_fps_before = Engine.max_fps
	Engine.max_fps = frames_per_second


## Turns physics interpolation on or off while the scene is in the tree.
func interpolate_physics(on: bool) -> void:
	if not _interpolation_set:
		_interpolation_before = get_tree().physics_interpolation
		_interpolation_set = true
	get_tree().physics_interpolation = on


## The host's budget of `figure` at the tier in force, or `fallback` where the host gives none.
static func budget(figure: StringName, fallback: float) -> float:
	var host := GubbinsHost.get_installed()
	var value := host.budget(figure, host.tier_name())
	return fallback if is_nan(value) else value


func _exit_tree() -> void:
	if _max_fps_before >= 0:
		Engine.max_fps = _max_fps_before
		_max_fps_before = -1
	if _interpolation_set:
		get_tree().physics_interpolation = _interpolation_before
		_interpolation_set = false
