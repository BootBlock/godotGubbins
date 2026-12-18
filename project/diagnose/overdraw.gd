## Overdraw and transparency (GPU-FILL-001): a stack of faint transparent quads, each covering the whole view, so each
## pixel is blended once a quad while the geometry stays a handful of triangles. The count of layers is chosen, not
## derived from the rule's threshold (a time of the GPU): 128 full-view blends a pixel, with the geometry far under a
## quarter of its budgets, and whether they cost more than the proof budget's GPU time is what the windowed run shows.
extends "res://diagnose/proof_scene.gd"

const LAYERS := 128
const NEAREST := 1.0
const DEPTH_STEP := 0.05


func _ready() -> void:
	add_camera(Vector3.ZERO, Vector3(0, 0, -1))
	var material := StandardMaterial3D.new()
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	material.albedo_color = Color(0.6, 0.8, 1.0, 0.04)
	material.cull_mode = BaseMaterial3D.CULL_DISABLED
	var quad := QuadMesh.new()
	quad.material = material
	for layer in LAYERS:
		var distance := NEAREST + layer * DEPTH_STEP
		var instance := MeshInstance3D.new()
		instance.mesh = quad
		# Wide enough to cover the view at its distance, whatever the window's shape.
		instance.scale = Vector3.ONE * distance * 4.0
		instance.position = Vector3(0, 0, -distance)
		add_child(instance)
