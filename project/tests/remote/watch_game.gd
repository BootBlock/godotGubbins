## A small game for the record in tools/pitwall_check.py. It pauses itself as it starts, so its ticks are the steps of a
## record that was begun before the first one. Each fault comes in the ticks that the check names.
## Arguments after --: --busy for a game that runs and whose nodes move, which is the one to measure.
extends Node

const MOVERS := 200

var tick := 0
var spike := 1.0
var odd := 0.0
var push := Vector3(3, 4, 0)
var mixed: Variant = 1
var tint := Color.WHITE
## Wrong until the end of each step: a deferred call, a timer and a tween put them right.
var deferred := 1
var timed := 1
var tweened := 1
## Only `_process` changes it.
var drawn := 0
var api_key := 5
## How many wait for each physics frame. The addon has to be none of them without a record.
var listeners: int:
	get:
		return get_tree().physics_frame.get_connections().size()

var _movers: Array[Node3D] = []


func _ready() -> void:
	_add("Guest")
	_add("Walker")
	if "--busy" in OS.get_cmdline_user_args():
		for index in MOVERS:
			_movers.append(_add("Mover%d" % index))
	else:
		get_tree().paused = true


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
		30:
			$Guest.queue_free()
		35:
			_add("Guest").position.x = 7.0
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
