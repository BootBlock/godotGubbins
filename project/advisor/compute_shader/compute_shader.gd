## Many sparks round a home of their own (a compute shader): each place needs data that the script keeps for that spark,
## no spark needs another one, and only the drawing gets the result.
extends "res://diagnose/proof_scene.gd"

const STRIDE := 12
const SIZES: Array[int] = [6000, 12000, 24000]

var _fields: Array[MultiMesh] = []
var _homes := PackedVector3Array()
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
	for index in SIZES[-1]:
		_homes.append(Vector3(index % 150 - 75.0, index % 7, floorf(index / 150.0) * 0.3))


func _process(_delta: float) -> void:
	_turn = (_turn + 1) % _fields.size()
	_fly(_fields[_turn])


func _fly(field: MultiMesh) -> void:
	var count := field.instance_count
	GubbinsScope.begin(&"sparks.fly")
	GubbinsScope.elements(count)
	var time := Time.get_ticks_msec() * 0.001
	var out := PackedFloat32Array()
	out.resize(count * STRIDE)
	for i in count:
		var home := _homes[i]
		out[i * STRIDE] = 1.0
		out[i * STRIDE + 3] = home.x + sin(time + home.z)
		out[i * STRIDE + 5] = 1.0
		out[i * STRIDE + 7] = home.y + cos(time + home.x)
		out[i * STRIDE + 10] = 1.0
		out[i * STRIDE + 11] = home.z
	field.buffer = out
	GubbinsScope.end()
