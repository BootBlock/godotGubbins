## Reeds that sway as a function of the time (a vertex shader): each value of an instance comes from its number and from
## one clock, and only the drawing gets it. One field is filled on each frame, of three sizes, so that the way the time
## grows with the instances can be measured.
extends "res://diagnose/proof_scene.gd"

const STRIDE := 12
const SIZES: Array[int] = [1000, 2000, 4000]

var _fields: Array[MultiMesh] = []
var _turn := 0


func _ready() -> void:
	add_camera(Vector3(0, 12, 30), Vector3.ZERO)
	for size in SIZES:
		var field := MultiMesh.new()
		field.transform_format = MultiMesh.TRANSFORM_3D
		field.mesh = BoxMesh.new()
		field.instance_count = size
		var shown := MultiMeshInstance3D.new()
		shown.multimesh = field
		shown.custom_aabb = AABB(Vector3(-50, -50, -50), Vector3(100, 100, 100))
		add_child(shown)
		_fields.append(field)


func _process(_delta: float) -> void:
	_turn = (_turn + 1) % _fields.size()
	_sway(_fields[_turn], _turn)


func _sway(field: MultiMesh, row: int) -> void:
	var count := field.instance_count
	GubbinsScope.begin(&"reeds.sway")
	GubbinsScope.elements(count)
	var time := Time.get_ticks_msec() * 0.001
	var out := PackedFloat32Array()
	out.resize(count * STRIDE)
	for i in count:
		var lean := sin(time + i * 0.1) * 0.3
		out[i * STRIDE] = 1.0
		out[i * STRIDE + 1] = lean
		out[i * STRIDE + 3] = i % 50 - 25.0
		out[i * STRIDE + 5] = 1.0
		out[i * STRIDE + 7] = row * 2.0
		out[i * STRIDE + 10] = 1.0
		out[i * STRIDE + 11] = floorf(i / 50.0) + lean
	field.buffer = out
	GubbinsScope.end()
