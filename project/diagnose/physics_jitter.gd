## Physics jitter without interpolation (PHYS-JITTER-001): a body that never sleeps and a body moved each physics
## step, drawn at 90 frames a second over 60 physics steps, with physics interpolation off: each frame shows the
## bodies where the last step left them, a step early or late.
extends "res://diagnose/proof_scene.gd"

const FRAME_RATE := 90
## How far the moved body swings, in metres, and how fast, in radians a second.
const SWING := 3.0
const SWING_RATE := 2.0

var _mover: AnimatableBody3D
var _time := 0.0


func _ready() -> void:
	hold_frame_rate(FRAME_RATE)
	interpolate_physics(false)
	add_camera(Vector3(0, 4, 10), Vector3.ZERO)
	var ground := StaticBody3D.new()
	var ground_shape := CollisionShape3D.new()
	ground_shape.shape = WorldBoundaryShape3D.new()
	ground.add_child(ground_shape)
	add_child(ground)
	var ball := RigidBody3D.new()
	ball.can_sleep = false
	ball.position = Vector3(0, 2, 0)
	var ball_shape := CollisionShape3D.new()
	ball_shape.shape = SphereShape3D.new()
	ball.add_child(ball_shape)
	var ball_mesh := MeshInstance3D.new()
	ball_mesh.mesh = SphereMesh.new()
	ball.add_child(ball_mesh)
	add_child(ball)
	_mover = AnimatableBody3D.new()
	var mover_shape := CollisionShape3D.new()
	mover_shape.shape = BoxShape3D.new()
	_mover.add_child(mover_shape)
	var mover_mesh := MeshInstance3D.new()
	mover_mesh.mesh = BoxMesh.new()
	_mover.add_child(mover_mesh)
	_mover.position = Vector3(0, 0.5, -2)
	add_child(_mover)


func _physics_process(delta: float) -> void:
	_time += delta
	_mover.position.x = sin(_time * SWING_RATE) * SWING
