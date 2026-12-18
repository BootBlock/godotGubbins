## Global illumination and volumetrics (GPU-GI-001): SDFGI and volumetric fog on, over a small lit room: the effects'
## cost is per pixel and per probe, whatever the scene holds.
extends "res://diagnose/proof_scene.gd"


func _ready() -> void:
	add_camera(Vector3(0, 3, 8), Vector3(0, 1, 0))
	var environment := Environment.new()
	environment.background_mode = Environment.BG_COLOR
	environment.background_color = Color(0.1, 0.12, 0.15)
	environment.sdfgi_enabled = true
	environment.volumetric_fog_enabled = true
	environment.volumetric_fog_density = 0.05
	var world := WorldEnvironment.new()
	world.environment = environment
	add_child(world)
	var sun := DirectionalLight3D.new()
	sun.rotation = Vector3(-0.9, 0.6, 0.0)
	add_child(sun)
	for size: Vector3 in [Vector3(12, 0.2, 12), Vector3(0.2, 4, 12), Vector3(12, 4, 0.2)]:
		var mesh := BoxMesh.new()
		mesh.size = size
		var instance := MeshInstance3D.new()
		instance.mesh = mesh
		instance.position = Vector3(-6 if size.x < 1 else 0, size.y / 2.0, -6 if size.z < 1 else 0)
		add_child(instance)
