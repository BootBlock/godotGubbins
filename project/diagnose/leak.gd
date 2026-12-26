## A leak (MEM-LEAK-001): two nodes a second made and never added to the tree nor freed, as a game that takes nodes
## out of the tree and forgets them does. They are freed as the scene leaves, so a run leaves no leak behind.
extends "res://diagnose/proof_scene.gd"

## Sized from the rule's threshold, `slope(orphan_nodes, 5s) > 0.5`: the slope is a least-squares fit over six window
## values a second apart, whose weights are (t - 2.5) / 17.5 for t = 0..5, so a count off by up to one node at each
## window (its phase against the windows) moves it by at most 9 / 17.5, about 0.51 a second. A rate past
## 0.5 + 0.51 crosses the threshold however the counts fall; two a second is the first whole rate past it.
const PER_SECOND := 2.0

var _leaked: Array[Node] = []


func _ready() -> void:
	cause_each(PER_SECOND, _leak)


func _leak() -> void:
	_leaked.append(Node.new())


func _exit_tree() -> void:
	super()
	for node in _leaked:
		node.free()
	_leaked.clear()
