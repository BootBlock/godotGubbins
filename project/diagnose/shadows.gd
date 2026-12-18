## Shadow cost (GPU-SHADOW-001): eight omni lights with shadows over a dozen dense spheres, so each light draws every
## sphere into the six faces of its shadow map, and the shadow passes draw far more than the camera sees. The count
## of lights is chosen, not derived from the rule's threshold (a time of the GPU): eight shadowed lights, each drawing
## the spheres in its range into up to six faces, are meant to put the shadow passes past what the camera sees, and
## whether they do, and cost more than the proof budget's GPU time, is what the windowed run shows.
extends "res://diagnose/proof_scene.gd"

const LIGHTS := 8
const SPHERES := 12
const RING := 6.0


func _ready() -> void:
	add_camera(Vector3(0, 9, 14), Vector3.ZERO)
	var ground := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(40, 40)
	ground.mesh = plane
	add_child(ground)
	var sphere := SphereMesh.new()
	sphere.radial_segments = 128
	sphere.rings = 64
	for index in SPHERES:
		var instance := MeshInstance3D.new()
		instance.mesh = sphere
		var angle := TAU * index / SPHERES
		instance.position = Vector3(cos(angle) * RING * 0.6, 1.0, sin(angle) * RING * 0.6)
		add_child(instance)
	for index in LIGHTS:
		var light := OmniLight3D.new()
		light.shadow_enabled = true
		light.omni_range = RING * 2.0
		var angle := TAU * (index + 0.5) / LIGHTS
		light.position = Vector3(cos(angle) * RING, 3.0, sin(angle) * RING)
		add_child(light)
