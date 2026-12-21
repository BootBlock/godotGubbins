## Work that need not be done (do less work): 400 props, 90 % of them behind the camera and 90 % of them still, each
## turned by a step of its own on every frame. Few elements, each a node of its own, whose angle is a function of time.
extends "res://diagnose/proof_scene.gd"

const PROPS := 400
const IN_VIEW := 40
const COLUMNS := 8
const SPACING := 1.5
## One prop in this many turns.
const TURNS_ONE_IN := 10
const TURN_SPEED := 1.2

var _props: Array[Node3D] = []
var _angles := PackedFloat32Array()
var _speeds := PackedFloat32Array()


func _ready() -> void:
	add_camera(Vector3(0, 4, 0), Vector3(0, 0, -12))
	var sun := DirectionalLight3D.new()
	sun.rotation = Vector3(-0.8, 0.5, 0.0)
	add_child(sun)
	var mesh := BoxMesh.new()
	for index in PROPS:
		var prop := MeshInstance3D.new()
		prop.mesh = mesh
		# The first ones stand before the camera, the rest behind it.
		var place := index if index < IN_VIEW else index - IN_VIEW
		var row := floori(float(place) / COLUMNS)
		var depth := -10.0 - row * SPACING if index < IN_VIEW else 10.0 + row * SPACING
		prop.position = Vector3((place % COLUMNS - (COLUMNS - 1) / 2.0) * SPACING, 0.0, depth)
		add_child(prop)
		_props.append(prop)
		_angles.append(0.0)
		_speeds.append(TURN_SPEED if index % TURNS_ONE_IN == 0 else 0.0)


func _process(delta: float) -> void:
	for index in _props.size():
		var prop := _props[index]
		GubbinsScope.begin_for(&"props.turn", prop)
		_angles[index] += _speeds[index] * delta
		prop.rotation.y = _angles[index]
		GubbinsScope.end_with(prop.rotation)
