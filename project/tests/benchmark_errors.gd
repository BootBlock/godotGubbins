## Work that a script error stops in a measured frame, which a cost scope marks.
extends Node

const WARM_UP := 5
const BAD_FRAME := 3

var _frame := 0


func start(_tree: SceneTree, _run: GubbinsBenchmarkRun, _options: Dictionary) -> Dictionary:
	return {}


func _process(_delta: float) -> void:
	_frame += 1
	if _frame == WARM_UP + BAD_FRAME:
		GubbinsScope.begin(&"bad_frame")
		GubbinsScope.end()
		var nothing: Variant = null
		nothing.stop_here()
