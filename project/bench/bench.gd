## The fixed bench: a camera flown round a fixed path over a fixed scene, uncapped, timing every frame. It is the test
## fixture an A/B run of the suite measures on (each condition in a process of its own), not a general benchmark.
##
## Run: godot --path project res://bench/bench.tscn -- [--duration=<seconds>] [--warm-up=<seconds>] [--report=<file>]
##     [--redline=none|opened-closed|open|overlay|render-time|diagnosis] [--tab=<index>] [--capture=<png file>]
##     [--ui-scale=<scale>] [--font=<system font name>] [--msdf] [--scheme=dark|light|high_contrast]
##     [--max-fps=<frames a second; 0, the default, uncapped>]
## It quits when the run ends, with exit code 0 when it timed frames and 1 when it timed none. The report is JSON: the
## settings, the figures of the frame, its work and the work's parts (physics, process, draw), the machine's memory as
## the run ended, and Redline's condition with the board's own time and the text it wrote a second. The board's time
## is also timed each frame: its figures, and the frames over the plan's peak target with the texts each one shaped,
## which tell a burst of text from anything else.
##
## Redline's conditions, the A/B of tools/redline_ab.py: none (never made), opened-closed (made, shown for a moment,
## then hidden for the whole run), open (the panel shown on the tab given), overlay (the compact overlay of the shared
## pins), render-time (no board: only the render-time probe a board holds while it shows the GPU time, so the A/B can
## tell the probe's cost from the board's), diagnosis (no board: only the shared diagnosis runs, as while an agent asks
## for its findings; the report has the time that its start took). --capture saves the window's last frame, for a look at the panel or overlay
## as it draws. --ui-scale sizes the board's text and spacing; --font draws it in a system font in place of the
## theme's, and --msdf makes that font a multichannel signed distance field one (the board's shaped-text path), so a
## look covers each way text is drawn; --scheme chooses the suite's palette.
extends Node3D

const DEFAULT_DURATION_S := 20.0
const DEFAULT_WARM_UP_S := 2.0
const SCHEMES := {"dark": GubbinsHost.SCHEME_DARK, "light": GubbinsHost.SCHEME_LIGHT,
		"high_contrast": GubbinsHost.SCHEME_HIGH_CONTRAST}
const DEFAULT_REPORT := "user://gubbins/bench/last.json"
## The layout of the scene: a grid of props, every one placed from the one seed.
const SEED := 20261213
const GRID := 20
const SPACING := 3.0
## The path: a circle round the grid's centre, flown once a lap time, the camera looking at the centre.
const PATH_RADIUS := 26.0
const PATH_HEIGHT := 9.0
const LAP_S := 20.0
## The plan's peak target for the board's own time a frame, and how many frames over it the report lists.
const PEAK_TARGET_USEC := 50
const OVER_PEAK_LISTED := 32
## The panel's width, and its margin from the window's edges, in pixels.
const PANEL_WIDTH := 440.0
const PANEL_MARGIN := 16

@onready var _camera: Camera3D = %Camera
@onready var _props: Node3D = %Props

var _duration_s := DEFAULT_DURATION_S
var _warm_up_s := DEFAULT_WARM_UP_S
var _report_path := DEFAULT_REPORT
## Uncapped by default. A cap paces the frames as a game does, so the processor and the graphics card are no longer
## saturated and a cost that is only a wait for the card (one more thing drawn a frame) can be told from work.
var _max_fps := 0
var _elapsed_s := 0.0
var _probes: GubbinsProbes
var _sampler: GubbinsSampler
var _diagnosis_start_usec := 0
## Each part of the frame the report gives, by its key there: the whole frame, the main thread's work, and the work's
## parts, so a cost shows whether it fell in the process step or the draw.
const PARTS := {
	"frame_ms": GubbinsSampler.PART_FRAME,
	"work_ms": GubbinsSampler.PART_WORK,
	"physics_ms": GubbinsSampler.PART_PHYSICS,
	"process_ms": GubbinsSampler.PART_PROCESS,
	"draw_ms": GubbinsSampler.PART_DRAW,
}
## A run of each part, by its key in PARTS.
var _runs: Dictionary[String, GubbinsRunStats] = {}
var _measuring := false
var _redline := "none"
var _tab := 0
var _capture_path := ""
var _ui_scale := 1.0
var _font_name := ""
var _msdf := false
var _scheme := "dark"
var _render_time_probe := false
var _board: GubbinsBoard
var _writes_at_start := 0
## The board's own time each measured frame, in milliseconds, and the frames over the peak target: [microseconds, texts].
var _self := GubbinsRunStats.new()
var _over_peak: Array[PackedInt64Array] = []
var _writes_seen := 0


func _ready() -> void:
	_read_arguments()
	if not SCHEMES.has(_scheme):
		printerr("--scheme is %s. It must be one of: %s." % [_scheme, ", ".join(SCHEMES.keys())])
		set_process(false)
		get_tree().quit(1)
		return
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	Engine.max_fps = _max_fps
	_place_props()
	_probes = GubbinsProbes.get_shared()
	_sampler = _probes.acquire_sampler()
	_make_redline()


func _process(delta: float) -> void:
	_elapsed_s += delta
	var angle := TAU * fmod(_elapsed_s, LAP_S) / LAP_S
	_camera.position = Vector3(cos(angle) * PATH_RADIUS, PATH_HEIGHT, sin(angle) * PATH_RADIUS)
	_camera.look_at(Vector3.ZERO)
	if not _measuring and _elapsed_s >= _warm_up_s:
		_measuring = true
		_reserve_runs()
		# Starts the memory reader's thread, so the report's reading is in force by the end.
		GubbinsMachineMemory.physical_bytes()
		for key: String in PARTS:
			_sampler.attach_run(PARTS[key], _runs[key])
		if _board != null:
			_writes_at_start = _board.get_text_writes()
			_writes_seen = _writes_at_start
	elif _measuring and _elapsed_s >= _warm_up_s + _duration_s:
		_finish()
	elif _measuring and _board != null and _board.is_active():
		_time_board()


## Records the board's time in its last frame (it is processed after this node, its ancestor), with the texts it shaped.
## Only an active board is timed: a hidden one does no work, and its last time is that of the frame it last worked.
func _time_board() -> void:
	var cost := _board.get_last_self_time_usec()
	var writes := _board.get_text_writes()
	_self.add(cost / 1000.0)
	if cost > PEAK_TARGET_USEC and _over_peak.size() < OVER_PEAK_LISTED:
		_over_peak.append(PackedInt64Array([cost, writes - _writes_seen]))
	_writes_seen = writes


## Sizes the runs for the whole measured time at twice the warm-up's frame rate, so they grow during the run only if
## its frame rate more than doubles.
func _reserve_runs() -> void:
	var rate := _sampler.get_frames_timed() / maxf(_elapsed_s, 0.001)
	var frames := int(ceilf(maxf(rate, 60.0) * 2.0 * _duration_s))
	for key: String in PARTS:
		_runs[key] = GubbinsRunStats.new()
		_runs[key].reserve(frames)
	_self.reserve(frames)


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
			"--redline":
				_redline = parts[1]
			"--tab":
				_tab = int(parts[1])
			"--capture":
				_capture_path = parts[1]
			"--ui-scale":
				_ui_scale = clampf(float(parts[1]), 0.5, 4.0)
			"--font":
				_font_name = parts[1]
			"--msdf":
				_msdf = true
			"--scheme":
				_scheme = parts[1]
			"--max-fps":
				_max_fps = maxi(int(parts[1]), 0)


## Makes the board of the condition asked for, in a layer of its own over the scene.
func _make_redline() -> void:
	if _redline == "none":
		return
	if _redline == "render-time":
		_probes.acquire_render_time(get_viewport().get_viewport_rid())
		return
	if _redline == "diagnosis":
		var began := Time.get_ticks_usec()
		GubbinsDiagnosis.get_shared().acquire()
		_diagnosis_start_usec = Time.get_ticks_usec() - began
		return
	GubbinsHost.get_installed().colour_scheme = SCHEMES[_scheme]
	var layer := CanvasLayer.new()
	add_child(layer)
	if _redline == "overlay":
		_board = GubbinsOverlay.new()
	else:
		var panel := GubbinsPanelView.new()
		# The panel spans the window's height less a margin, so a capture shows its footer.
		panel.size.x = PANEL_WIDTH
		panel.set_anchors_and_offsets_preset(Control.PRESET_LEFT_WIDE, Control.PRESET_MODE_KEEP_WIDTH, PANEL_MARGIN)
		panel.current_tab = _tab
		_board = panel
	_board.ui_scale = _ui_scale
	if not _font_name.is_empty() or _msdf:
		var font := SystemFont.new()
		if not _font_name.is_empty():
			font.font_names = PackedStringArray([_font_name])
		font.multichannel_signed_distance_field = _msdf
		GubbinsHost.get_installed().suite_theme().set_font(&"font", &"GubbinsBoard", font)
	layer.add_child(_board)
	if _redline == "opened-closed":
		for frame in 3:
			await get_tree().process_frame
		_board.visible = false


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
	if not _capture_path.is_empty():
		DirAccess.make_dir_recursive_absolute(_capture_path.get_base_dir())
		get_viewport().get_texture().get_image().save_png(_capture_path)
	# The render-time probe the condition held (a board holds it while it shows the GPU time), read before release.
	_render_time_probe = _probes.get_render_time_viewport_count() > 0
	for run: GubbinsRunStats in _runs.values():
		_sampler.detach_run(run)
	_probes.release_sampler()
	if _redline == "render-time":
		_probes.release_render_time(get_viewport().get_viewport_rid())
	if _redline == "diagnosis":
		GubbinsDiagnosis.get_shared().release()
	print("bench frame: ", _runs["frame_ms"].describe())
	print("bench work: ", _runs["work_ms"].describe())
	var report := {
		"duration_s": _duration_s,
		"warm_up_s": _warm_up_s,
		"max_fps": _max_fps,
		"engine": Engine.get_version_info().get("string", ""),
		"library": GubbinsInfo.get_feature_tag(),
		"redline": _redline_report(),
		"machine_memory": {
			"physical_bytes": GubbinsMachineMemory.physical_bytes(),
			"physical_free_bytes": GubbinsMachineMemory.physical_free_bytes(),
		},
	}
	for key: String in PARTS:
		report[key] = _figures(_runs[key])
	DirAccess.make_dir_recursive_absolute(_report_path.get_base_dir())
	var file := FileAccess.open(_report_path, FileAccess.WRITE)
	if file == null:
		printerr("bench: the report could not be written to ", _report_path)
	else:
		file.store_string(JSON.stringify(report, "\t"))
	get_tree().quit(0 if _runs["frame_ms"].count() > 0 else 1)


func _redline_report() -> Dictionary:
	var report := {"condition": _redline, "tab": _tab,
			"ui_scale": _ui_scale, "font": _font_name, "msdf": _msdf,
			"scheme": _scheme}
	report["render_time_probe"] = _render_time_probe
	if _redline == "diagnosis":
		report["diagnosis_start_usec"] = _diagnosis_start_usec
	if _board != null:
		report["active"] = _board.is_active()
		report["rows"] = _board.get_row_count()
		# The board's own time over the run's last 10 seconds.
		report["self_mean_usec"] = _board.get_self_time_mean_usec()
		report["self_worst_usec"] = _board.get_self_time_worst_usec()
		report["text_writes_per_second"] = (_board.get_text_writes() - _writes_at_start) / _duration_s
		report["self_ms"] = _figures(_self)
		report["over_peak"] = _over_peak.map(func(frame: PackedInt64Array) -> Array: return Array(frame))
	return report


func _figures(run: GubbinsRunStats) -> Dictionary:
	return {
		"count": run.count(),
		"mean": run.mean(),
		"median": run.median(),
		"p99": run.percentile(0.99),
		"p999": run.percentile(0.999),
		"worst": run.worst(),
	}
