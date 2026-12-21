## A costly way to write a cheap thing (script fix): units look for their nearest neighbour with a search of every unit
## for every unit, in untyped code that looks each node up in the tree inside the inner loop.
extends "res://diagnose/proof_scene.gd"

const UNITS := 40
const RING := 6.0
const DRIFT := 0.7

var _crowd := Node3D.new()
var _names = []
var _nearest = {}
var _time := 0.0


func _ready() -> void:
	add_camera(Vector3(0, 12, 10), Vector3.ZERO)
	var sun := DirectionalLight3D.new()
	sun.rotation = Vector3(-0.8, 0.5, 0.0)
	add_child(sun)
	add_child(_crowd)
	var mesh := BoxMesh.new()
	mesh.size = Vector3(0.3, 0.3, 0.6)
	for index in UNITS:
		var unit := MeshInstance3D.new()
		unit.name = "Unit%d" % index
		unit.mesh = mesh
		_crowd.add_child(unit)
		_names.append(unit.name)


func _process(delta: float) -> void:
	_move_units(delta)
	GubbinsScope.begin(&"units.nearest")
	GubbinsScope.elements(UNITS)
	var total = 0.0
	for unit in _names:
		var best = null
		var best_distance = INF
		for other in _names:
			if other == unit:
				continue
			var distance = _crowd.get_node(str(unit)).position.distance_to(_crowd.get_node(str(other)).position)
			if distance < best_distance:
				best = other
				best_distance = distance
		_nearest[unit] = best
		total += best_distance
	GubbinsScope.end_with(total)
	_face_nearest()


## Moves each unit along a path of its own, so the nearest changes from frame to frame.
func _move_units(delta: float) -> void:
	_time += delta
	for index in UNITS:
		var angle := _time * DRIFT * (1.0 + index % 5) + index
		var unit: Node3D = _crowd.get_node(str(_names[index]))
		unit.position = Vector3(cos(angle), 0.0, sin(angle * 1.3)) * RING


func _face_nearest() -> void:
	for unit_name in _nearest:
		var unit: Node3D = _crowd.get_node(str(unit_name))
		var other: Node3D = _crowd.get_node(str(_nearest[unit_name]))
		if not unit.position.is_equal_approx(other.position):
			unit.look_at_from_position(unit.position, other.position)
