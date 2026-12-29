## A small game for the record in tools/pitwall_check.py. It pauses itself as it starts, so its ticks are the steps of a
## record that was begun before the first one. Each fault comes in the ticks that the check names.
## Arguments after --: --busy for a game that runs and whose nodes move, which is the one to measure: `cost` has
## what its steps took with a record and without one.
## --reload loads the scene again in tick 5.
extends Node

const MOVERS := 200


## Its value ends the node above it, and so itself, when it is read in tick 22.
class Trap extends Node:
	var game: Node

	var value: int:
		get:
			if game.tick == 22:
				get_parent().free()
			return 5


static var has_reloaded := false

var tick := 0
var spike := 1.0
var odd := 0.0
var push := Vector3(3, 4, 0)
var mixed: Variant = 1
var tint := Color.WHITE
var lights: Array[int] = [1, 2]
var is_even: bool:
	get:
		return tick % 2 == 0
## Wrong until the end of each step: a deferred call, a timer and a tween put them right.
var deferred := 1
var timed := 1
var tweened := 1
## Only `_process` changes it.
var drawn := 0
var api_key := 5
## How many wait for each physics frame, without this game itself. The addon has to be none of them without a record.
var listeners: int:
	get:
		return get_tree().physics_frame.get_connections().size() - _own_listeners

## From the start of each physics step to the next frame, in microseconds: without a record, and with one.
var cost: String:
	get:
		return "%s | %s" % _times.map(_cost_of)

var _diver: Node3D
var _movers: Array[Node3D] = []
var _times: Array[PackedInt64Array] = [[], []]
var _began := 0
var _own_listeners := 0


func _ready() -> void:
	_add("Guest")
	_add("Walker")
	_diver = _add("Diver")
	_diver.position.x = 3.0
	var trap := Trap.new()
	trap.name = "Trap"
	trap.game = self
	_add("Cage").add_child(trap)
	if "--busy" in OS.get_cmdline_user_args():
		for index in MOVERS:
			_movers.append(_add("Mover%d" % index))
		# The first of the listeners, so that all the work of a record is after it.
		get_tree().physics_frame.connect(func() -> void: _began = Time.get_ticks_usec())
		_own_listeners = 1
		get_tree().process_frame.connect(_on_frame)
	elif not has_reloaded:
		get_tree().paused = true


func _on_frame() -> void:
	if _began > 0:
		_times[int(listeners > 0)].append(Time.get_ticks_usec() - _began)
		_began = 0


## The number of steps, and the middle and the mean of their times. The slowest twentieth is other work of the computer.
func _cost_of(times: PackedInt64Array) -> String:
	var sorted := times.duplicate()
	sorted.sort()
	var kept := sorted.slice(0, sorted.size() * 19 / 20)
	var sum := 0
	for time in kept:
		sum += time
	return "%d steps, middle %d, mean %.2f" % [times.size(), 0 if kept.is_empty() else sorted[sorted.size() / 2], sum / maxf(kept.size(), 1.0)]


## `fading` is a property until tick 84.
func _get(property: StringName) -> Variant:
	return tick if property == &"fading" and tick < 84 else null


func _add(title: String) -> Node3D:
	var node := Node3D.new()
	node.name = title
	add_child(node)
	return node


func _process(_delta: float) -> void:
	drawn += 1


func _physics_process(_delta: float) -> void:
	tick += 1
	for mover in _movers:
		mover.position = Vector3(sin(tick * 0.01), mover.position.y + 0.001, 0)
	spike = {10: 8.0, 11: 9.5, 12: 7.0, 20: -3.0}.get(tick, 1.0)
	odd = {14: NAN, 15: INF}.get(tick, 0.5)
	push = Vector3(30, 40, 0) if tick == 25 else Vector3(3, 4, 0)
	mixed = "text" if tick in [27, 28] else 1
	_set_late()
	match tick:
		5 when "--reload" in OS.get_cmdline_user_args() and not has_reloaded:
			has_reloaded = true
			get_tree().reload_current_scene()
		16:
			remove_child(_diver)
		19:
			add_child(_diver)
		30:
			$Guest.queue_free()
		35:
			_add("Guest").position.x = 7.0
			$Guest.scale.x = 0.9
		40:
			$Walker.name = "Runner"
		45:
			_add("Late").position.x = 2.0


func _set_late() -> void:
	deferred = -1
	timed = -1
	tweened = -1
	set_deferred(&"deferred", 1)
	get_tree().create_timer(0.0, true, true).timeout.connect(func() -> void: timed = 1)
	create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS).tween_callback(func() -> void: tweened = 1)
