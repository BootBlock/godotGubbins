## Starts the work of the sums benchmark: a node that adds numbers for `work_usec` microseconds a frame, inside a cost
## scope. The game's own words for a condition (`work_usec`) mean nothing to the suite.
extends Node

var _work_usec := 0


func start(_tree: SceneTree, _run: GubbinsBenchmarkRun, options: Dictionary) -> Dictionary:
	_work_usec = options.get("work_usec", 0)
	return {"quality": "sample"}


func _process(_delta: float) -> void:
	GubbinsScope.begin(&"sums")
	var until := Time.get_ticks_usec() + _work_usec
	var sum := 0
	while Time.get_ticks_usec() < until:
		sum += 1
	GubbinsScope.end()
