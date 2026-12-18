## First-sight pipeline compiles (GPU-COMPILE-001): four times a second a mesh comes into view with a shader the game
## has never drawn, each with a blend and cull of its own, so the renderer compiles its pipelines as the frame draws,
## as a game whose new area shows new materials does.
extends "res://diagnose/proof_scene.gd"

const PER_SECOND := 4.0
## The render modes the new shaders take in turn.
const MODES: Array[String] = ["blend_mix", "blend_add, cull_disabled", "blend_mul, depth_draw_always",
		"unshaded, cull_front"]

var _shown := 0


func _ready() -> void:
	add_camera(Vector3(0, 0, 6), Vector3.ZERO)
	var light := DirectionalLight3D.new()
	light.rotation = Vector3(-0.7, 0.4, 0.0)
	add_child(light)
	var timer := Timer.new()
	timer.wait_time = 1.0 / PER_SECOND
	timer.timeout.connect(_show_new)
	add_child(timer)
	timer.start()


func _show_new() -> void:
	var shader := Shader.new()
	# A constant of its own makes each shader's code, and so its pipelines, new.
	shader.code = "shader_type spatial;\nrender_mode %s;\nvoid fragment() {\n\tALBEDO = vec3(%f, 0.5, 0.8);\n}\n" % [
			MODES[_shown % MODES.size()], fmod(_shown * 0.137, 1.0)]
	var material := ShaderMaterial.new()
	material.shader = shader
	var mesh := SphereMesh.new()
	mesh.material = material
	var instance := MeshInstance3D.new()
	instance.mesh = mesh
	instance.position = Vector3(fmod(_shown * 0.9, 6.0) - 3.0, fmod(_shown * 0.5, 3.0) - 1.5, 0)
	add_child(instance)
	_shown += 1
