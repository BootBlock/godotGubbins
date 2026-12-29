## Work that a script error stops in a measured frame, once in the process step and once in a physics step. A cost scope
## marks the frame of each.
extends Node

const BAD_PROCESS := 8
const BAD_PHYSICS := 10

var _broken := false
var _frame := 0
var _step := 0


func start(_tree: SceneTree, _run: GubbinsBenchmarkRun, options: Dictionary) -> Dictionary:
	_broken = options.get("broken", false)
	return {}


func _process(_delta: float) -> void:
	_frame += 1
	if _broken and _frame == BAD_PROCESS:
		GubbinsScope.begin(&"bad_process")
		GubbinsScope.end()
		var nothing: Variant = null
		nothing.stop_here()


func _physics_process(_delta: float) -> void:
	_step += 1
	if _broken and _step == BAD_PHYSICS:
		GubbinsScope.begin(&"bad_physics_process")
		GubbinsScope.end()
		var nothing: Variant = null
		nothing.stop_there()
