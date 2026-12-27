## The near copy of `vertex_shader.gd`: the lean of each reed is stepped by the frame's time and kept. So a vertex shader
## has no way to know it.
extends "res://diagnose/proof_scene.gd"

const STRIDE := 12
const SIZES: Array[int] = [1000, 2000, 4000]

var _fields: Array[MultiMesh] = []
var _leans := PackedFloat32Array()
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
	_leans.resize(SIZES.max())


func _process(delta: float) -> void:
	_turn = (_turn + 1) % _fields.size()
	_sway(_fields[_turn], _turn, delta)


func _sway(field: MultiMesh, row: int, delta: float) -> void:
	var count := field.instance_count
	GubbinsScope.begin(&"reeds.sway")
	GubbinsScope.elements(count)
	var out := PackedFloat32Array()
	out.resize(count * STRIDE)
	for i in count:
		_leans[i] = fmod(_leans[i] + delta, 1.0)
		var lean := _leans[i]
		out[i * STRIDE] = 1.0
		out[i * STRIDE + 1] = lean
		out[i * STRIDE + 3] = i % 50 - 25.0
		out[i * STRIDE + 5] = 1.0
		out[i * STRIDE + 7] = row * 2.0
		out[i * STRIDE + 10] = 1.0
		out[i * STRIDE + 11] = floorf(i / 50.0) + lean
	field.buffer = out
	GubbinsScope.end()
