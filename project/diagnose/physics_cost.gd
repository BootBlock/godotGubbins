## Physics cost (PHYS-COST-001): a bin of boxes, each awake and touching its neighbours, so each physics step solves
## them all. Physics interpolation is on, so the bodies move smoothly and only their cost is the cause.
extends "res://diagnose/proof_scene.gd"

## The boxes, in a square of SIDE by SIDE, LAYERS high.
const SIDE := 10
const LAYERS := 8
const BOX := 0.5
const BIN := 6.0


func _ready() -> void:
	interpolate_physics(true)
	add_camera(Vector3(0, 10, 14), Vector3(0, 2, 0))
	_add_wall(Vector3(0, 0, 0), Vector3(BIN * 2, 0.2, BIN * 2))
	for side in [-1.0, 1.0]:
		_add_wall(Vector3(side * BIN, 3, 0), Vector3(0.2, 6, BIN * 2))
		_add_wall(Vector3(0, 3, side * BIN), Vector3(BIN * 2, 6, 0.2))
	var shape := BoxShape3D.new()
	shape.size = Vector3.ONE * BOX
	var mesh := BoxMesh.new()
	mesh.size = shape.size
	for layer in LAYERS:
		for row in SIDE:
			for column in SIDE:
				var body := RigidBody3D.new()
				body.can_sleep = false
				body.position = Vector3((column - SIDE / 2.0) * BOX * 1.05, 0.5 + layer * BOX * 1.05,
						(row - SIDE / 2.0) * BOX * 1.05)
				var collision := CollisionShape3D.new()
				collision.shape = shape
				body.add_child(collision)
				var instance := MeshInstance3D.new()
				instance.mesh = mesh
				body.add_child(instance)
				add_child(body)


func _add_wall(at: Vector3, size: Vector3) -> void:
	var wall := StaticBody3D.new()
	wall.position = at
	var collision := CollisionShape3D.new()
	var shape := BoxShape3D.new()
	shape.size = size
	collision.shape = shape
	wall.add_child(collision)
	add_child(wall)
