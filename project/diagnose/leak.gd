## A leak (MEM-LEAK-001): ten nodes a second made and never added to the tree nor freed, as a game that takes nodes
## out of the tree and forgets them does. They are freed as the scene leaves, so a run leaves no leak behind.
extends "res://diagnose/proof_scene.gd"

const PER_SECOND := 10.0

var _leaked: Array[Node] = []


func _ready() -> void:
	var timer := Timer.new()
	timer.wait_time = 1.0 / PER_SECOND
	timer.timeout.connect(_leak)
	add_child(timer)
	timer.start()


func _leak() -> void:
	_leaked.append(Node.new())


func _exit_tree() -> void:
	super()
	for node in _leaked:
		node.free()
	_leaked.clear()
