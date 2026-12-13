## The fixed bench: a camera flown round a fixed path over a fixed scene, uncapped, timing every frame. It is the test
## fixture an A/B run of the suite measures on (each condition in a process of its own), not a general benchmark.
##
## Run: godot --path project res://bench/bench.tscn -- [--duration=<seconds>] [--warm-up=<seconds>] [--report=<file>]
## It quits when the run ends, with exit code 0 when it timed frames and 1 when it timed none. The report is JSON: the
## settings, the frame and work figures, and the machine's memory as the run ended.
extends Node3D

const DEFAULT_DURATION_S := 20.0
const DEFAULT_WARM_UP_S := 2.0
const DEFAULT_REPORT := "user://gubbins/bench/last.json"
## The layout of the scene: a grid of props, every one placed from the one seed.
const SEED := 20261213
const GRID := 20
const SPACING := 3.0
## The path: a circle round the grid's centre, flown once a lap time, the camera looking at the centre.
const PATH_RADIUS := 26.0
const PATH_HEIGHT := 9.0
const LAP_S := 20.0

@onready var _camera: Camera3D = %Camera
@onready var _props: Node3D = %Props

var _duration_s := DEFAULT_DURATION_S
var _warm_up_s := DEFAULT_WARM_UP_S
var _report_path := DEFAULT_REPORT
var _elapsed_s := 0.0
var _probes: GubbinsProbes
var _sampler: GubbinsSampler
var _frames := GubbinsRunStats.new()
var _work := GubbinsRunStats.new()
var _measuring := false


func _ready() -> void:
	_read_arguments()
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	Engine.max_fps = 0
	_place_props()
	_probes = GubbinsProbes.get_shared()
	_sampler = _probes.acquire_sampler()


func _process(delta: float) -> void:
	_elapsed_s += delta
	var angle := TAU * fmod(_elapsed_s, LAP_S) / LAP_S
	_camera.position = Vector3(cos(angle) * PATH_RADIUS, PATH_HEIGHT, sin(angle) * PATH_RADIUS)
	_camera.look_at(Vector3.ZERO)
	if not _measuring and _elapsed_s >= _warm_up_s:
		_measuring = true
		_reserve_runs()
		# Starts the memory reader on the worker pool, so the report's reading is in force by the end.
		GubbinsMachineMemory.in_use_bytes()
		_sampler.attach_run(GubbinsSampler.PART_FRAME, _frames)
		_sampler.attach_run(GubbinsSampler.PART_WORK, _work)
	elif _measuring and _elapsed_s >= _warm_up_s + _duration_s:
		_finish()


## Sizes the runs for the whole measured time at twice the warm-up's frame rate, so they grow during the run only if
## its frame rate more than doubles.
func _reserve_runs() -> void:
	var rate := _sampler.get_frames_timed() / maxf(_elapsed_s, 0.001)
	var frames := int(ceilf(maxf(rate, 60.0) * 2.0 * _duration_s))
	_frames.reserve(frames)
	_work.reserve(frames)


func _read_arguments() -> void:
	for argument in OS.get_cmdline_user_args():
		var parts := argument.split("=", true, 1)
		match parts[0]:
			"--duration":
				_duration_s = maxf(float(parts[1]), 0.1)
			"--warm-up":
				_warm_up_s = maxf(float(parts[1]), 0.0)
			"--report":
				_report_path = parts[1]


func _place_props() -> void:
	var random := RandomNumberGenerator.new()
	random.seed = SEED
	var meshes: Array[Mesh] = [BoxMesh.new(), SphereMesh.new(), CylinderMesh.new(), PrismMesh.new()]
	var materials: Array[StandardMaterial3D] = []
	for index in 8:
		var material := StandardMaterial3D.new()
		material.albedo_color = Color.from_hsv(index / 8.0, 0.55, 0.85)
		material.roughness = random.randf_range(0.2, 0.9)
		material.metallic = random.randf_range(0.0, 0.6)
		materials.append(material)
	var half := (GRID - 1) * SPACING * 0.5
	for row in GRID:
		for column in GRID:
			var prop := MeshInstance3D.new()
			prop.mesh = meshes[random.randi_range(0, meshes.size() - 1)]
			prop.material_override = materials[random.randi_range(0, materials.size() - 1)]
			prop.scale = Vector3.ONE * random.randf_range(0.6, 2.2)
			prop.position = Vector3(row * SPACING - half, prop.scale.y * 0.5, column * SPACING - half)
			prop.rotation.y = random.randf_range(0.0, TAU)
			_props.add_child(prop)


func _finish() -> void:
	set_process(false)
	_sampler.detach_run(_frames)
	_sampler.detach_run(_work)
	_probes.release_sampler()
	print("bench frame: ", _frames.describe())
	print("bench work: ", _work.describe())
	var report := {
		"duration_s": _duration_s,
		"warm_up_s": _warm_up_s,
		"engine": Engine.get_version_info().get("string", ""),
		"library": GubbinsInfo.get_feature_tag(),
		"frame_ms": _figures(_frames),
		"work_ms": _figures(_work),
		"machine_memory": {
			"physical_bytes": GubbinsMachineMemory.physical_bytes(),
			"in_use_bytes": GubbinsMachineMemory.in_use_bytes(),
		},
	}
	DirAccess.make_dir_recursive_absolute(_report_path.get_base_dir())
	var file := FileAccess.open(_report_path, FileAccess.WRITE)
	if file == null:
		printerr("bench: the report could not be written to ", _report_path)
	else:
		file.store_string(JSON.stringify(report, "\t"))
	get_tree().quit(0 if _frames.count() > 0 else 1)


func _figures(run: GubbinsRunStats) -> Dictionary:
	return {
		"count": run.count(),
		"mean": run.mean(),
		"median": run.median(),
		"p99": run.percentile(0.99),
		"p999": run.percentile(0.999),
		"worst": run.worst(),
	}
