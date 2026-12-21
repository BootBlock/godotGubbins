## Data-parallel work over many elements (GPU, compute): 65,536 particles, each stepped from its own last state by the
## same arithmetic, whose places go to a MultiMesh and to nothing else.
extends "res://diagnose/proof_scene.gd"

const PARTICLES := 65536
const SPREAD := 12.0
const GRAVITY := Vector3(0.0, -9.8, 0.0)
const DAMPING := 0.999
const BOUNCE := 0.8
## A MultiMesh's buffer holds twelve floats a 3D instance: its transform's three rows, the origin last in each.
const STRIDE := 12

var _positions := PackedVector3Array()
var _velocities := PackedVector3Array()
var _buffer := PackedFloat32Array()
var _instance: MultiMeshInstance3D


func _ready() -> void:
	add_camera(Vector3(0, 8, 20), Vector3(0, 4, 0))
	var mesh := QuadMesh.new()
	mesh.size = Vector2.ONE * 0.05
	var particles := MultiMesh.new()
	particles.transform_format = MultiMesh.TRANSFORM_3D
	particles.mesh = mesh
	particles.instance_count = PARTICLES
	_positions.resize(PARTICLES)
	_velocities.resize(PARTICLES)
	_buffer.resize(PARTICLES * STRIDE)
	var random := RandomNumberGenerator.new()
	random.seed = 7
	for index in PARTICLES:
		_positions[index] = Vector3(random.randf_range(-SPREAD, SPREAD), random.randf_range(0.0, SPREAD),
				random.randf_range(-SPREAD, SPREAD))
		_velocities[index] = Vector3(random.randf_range(-1.0, 1.0), random.randf_range(0.0, 4.0),
				random.randf_range(-1.0, 1.0))
		# The identity's axes, which never change.
		_buffer[index * STRIDE] = 1.0
		_buffer[index * STRIDE + 5] = 1.0
		_buffer[index * STRIDE + 10] = 1.0
	_instance = MultiMeshInstance3D.new()
	_instance.multimesh = particles
	_instance.custom_aabb = AABB(Vector3.ONE * -SPREAD * 2.0, Vector3.ONE * SPREAD * 4.0)
	add_child(_instance)


func _process(delta: float) -> void:
	GubbinsScope.begin_for(&"particles.step", _instance)
	GubbinsScope.elements(PARTICLES)
	for index in PARTICLES:
		var velocity := _velocities[index]
		velocity += GRAVITY * delta
		velocity *= DAMPING
		var place := _positions[index] + velocity * delta
		if place.y < 0.0:
			place.y = -place.y
			velocity.y = -velocity.y * BOUNCE
		_velocities[index] = velocity
		_positions[index] = place
		var row := index * STRIDE
		_buffer[row + 3] = place.x
		_buffer[row + 7] = place.y
		_buffer[row + 11] = place.z
	_instance.multimesh.buffer = _buffer
	GubbinsScope.end()
