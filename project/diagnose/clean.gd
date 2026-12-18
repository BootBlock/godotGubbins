## The clean scene: a lit box on the ground, seen by a camera, with nothing processing, nothing moving and nothing
## leaking. No rule of the core pack may fire on it.
extends "res://diagnose/proof_scene.gd"


func _ready() -> void:
	add_camera(Vector3(0, 3, 6), Vector3.ZERO)
	var sun := DirectionalLight3D.new()
	sun.rotation = Vector3(-0.8, 0.5, 0.0)
	add_child(sun)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(10, 10)
	ground.mesh = plane
	add_child(ground)
	var box := MeshInstance3D.new()
	box.mesh = BoxMesh.new()
	box.position = Vector3(0, 0.5, 0)
	add_child(box)
