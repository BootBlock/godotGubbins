## Too many draw calls (CPU-DRAWCALLS-001): half as many boxes again as the host's draw-call budget, each its own mesh
## and its own material, so none can be drawn with another and each is a draw call of its own.
extends "res://diagnose/proof_scene.gd"

const OVER_BUDGET := 1.5
const FALLBACK_BUDGET := 2000.0
const SPACING := 1.5


func _ready() -> void:
	var count := ceili(budget(&"draw_calls", FALLBACK_BUDGET) * OVER_BUDGET)
	var side := ceili(sqrt(float(count)))
	add_camera(Vector3(0, side * SPACING * 0.9, side * SPACING * 0.6), Vector3.ZERO)
	var light := DirectionalLight3D.new()
	light.rotation = Vector3(-1.0, 0.5, 0.0)
	add_child(light)
	for index in count:
		var mesh := BoxMesh.new()
		mesh.size = Vector3.ONE * (0.5 + 0.0001 * index)
		var material := StandardMaterial3D.new()
		material.albedo_color = Color.from_hsv(float(index) / count, 0.6, 0.9)
		mesh.material = material
		var instance := MeshInstance3D.new()
		instance.mesh = mesh
		instance.position = Vector3((index % side - side / 2.0) * SPACING, 0,
				(floori(float(index) / side) - side / 2.0) * SPACING)
		add_child(instance)
