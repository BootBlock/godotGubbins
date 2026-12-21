## Motion that only the drawing needs (GPU, vertex): 10,000 blades of grass whose sway is a function of their place and
## the time, each blade's transform worked out in a loop and set in the MultiMesh on every frame.
extends "res://diagnose/proof_scene.gd"

const SIDE := 100
const SPACING := 0.2
const SWAY := 0.25
const SWAY_SPEED := 1.7

var _roots := PackedVector3Array()
var _time := 0.0
var _instance: MultiMeshInstance3D


func _ready() -> void:
	add_camera(Vector3(0, 4, 14), Vector3.ZERO)
	var mesh := QuadMesh.new()
	mesh.size = Vector2(0.05, 0.6)
	mesh.center_offset = Vector3(0, 0.3, 0)
	for row in SIDE:
		for column in SIDE:
			_roots.append(Vector3((column - SIDE / 2.0) * SPACING, 0.0, (row - SIDE / 2.0) * SPACING))
	var grass := MultiMesh.new()
	grass.transform_format = MultiMesh.TRANSFORM_3D
	grass.mesh = mesh
	grass.instance_count = _roots.size()
	_instance = MultiMeshInstance3D.new()
	_instance.multimesh = grass
	_instance.custom_aabb = AABB(Vector3(-SIDE * SPACING, 0.0, -SIDE * SPACING) * 0.5,
			Vector3(SIDE * SPACING, 1.0, SIDE * SPACING))
	add_child(_instance)


func _process(delta: float) -> void:
	GubbinsScope.begin_for(&"grass.sway", _instance)
	GubbinsScope.elements(_roots.size())
	_time += delta
	var grass := _instance.multimesh
	for index in _roots.size():
		var root := _roots[index]
		var lean := sin(_time * SWAY_SPEED + root.x + root.z * 0.5) * SWAY
		grass.set_instance_transform(index, Transform3D(Basis(Vector3.BACK, lean), root))
	GubbinsScope.end()
