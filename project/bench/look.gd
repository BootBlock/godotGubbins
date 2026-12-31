## Draws every view of the suite over one fixed set of data and saves a picture of each: the panel, the overlay, the
## findings view and the prompt preview. Two looks, or one look before and after a change, are then compared on the same
## frames, findings and names. tools/look_pictures.py runs it, on a desktop that no screen shows.
##
## Run: godot --path project --script res://bench/look.gd -- --out=<folder> [--state=calm|spikes]
##     [--scheme=dark|light|high_contrast] [--scale=1] [--narrow] [--tab=0]
##
## The states: calm is a game that its frame cap holds at 60 frames a second with little work, and no finding; spikes is
## a game with too much work, hitches, findings and long names. The times of the frames, the values of the game's own rows and
## the figures that the findings are judged by are scripted. Every other figure (the memory, the draw calls, the time of
## the graphics card) is read from this process, so it differs a little from run to run.
extends SceneTree

const SCHEMES := {"dark": GubbinsHost.SCHEME_DARK, "light": GubbinsHost.SCHEME_LIGHT,
		"high_contrast": GubbinsHost.SCHEME_HIGH_CONTRAST}
const STATES: PackedStringArray = ["calm", "spikes"]
const RULES := "res://addons/gubbins/rules/core"
const CAP_FPS := 60
const FRAME_USEC := 16_667
const FRAMES := 1_500
const SEED := 20261231
## Every how many frames of the state `spikes` one is long, and the first of them.
const HITCH_EVERY := 97
const HITCH_FIRST := 1_130
## The size of the window and where the views stand in it, in pixels at 100 per cent.
const WINDOW := Vector2i(1500, 1000)
const PANEL := Rect2(16, 16, 440, 968)
const FINDINGS := Rect2(480, 16, 620, 968)
const NARROW_PANEL := 280.0
const NARROW_FINDINGS := 340.0
const GROUND := Color(0.25, 0.3, 0.35)
const SECOND := 1_000_000
## The windows a diagnosis is given: enough for every rule used here to raise its finding.
const WINDOWS := 12
## The frames a view is given to show its last change.
const SETTLE_FRAMES := 40
## What the findings of the state `spikes` come from. Each id is one of the core rules'.
const COSTLY := {
	"process.mean": 9.4, "process.p99": 21.0, "budget.process_ms": 4.0, "budget.frame_ms": 16.67, "frame.worst": 61.0,
	"draw_calls": 3400, "objects_drawn": 4100, "draw.mean": 6.2, "budget.draw_calls": 2000, "budget.draw_ms": 4.0,
	"gpu": 16.0, "budget.gpu_ms": 12.0, "shadow_primitives": 300_000, "visible_primitives": 100_000,
	"shadow_lights": 6, "shadow_draw_calls": 900, "render_pixels": 1920 * 1080, "log.per_second": 30.0, "log.per_frame": 0.5,
	"physics.mean": 5.1, "budget.physics_ms": 4.0, "physics_3d_active": 410, "physics_3d_pairs": 2900,
	"physics_3d_islands": 12, "nodes_processing": 1500, "budget.nodes_processing": 1000,
}


## A game's own rows, with names as long as games give them.
class GameRows extends GubbinsSource:
	const ROWS := {
		&"think": &"Enemies: think, choose a target and find a path",
		&"weather": &"Wetterübergangsberechnung",
		&"crowd": &"Crowd",
	}
	var values: PackedFloat64Array

	func _get_rows() -> Array[GubbinsRowSpec]:
		var rows: Array[GubbinsRowSpec] = []
		for id: StringName in ROWS:
			var row := GubbinsRowSpec.new()
			row.id = id
			row.label_key = ROWS[id]
			row.unit = GubbinsRowSpec.UNIT_MILLISECONDS
			row.precision = 2
			rows.append(row)
		return rows

	func _sample(_now_usec: int) -> PackedFloat64Array:
		return values


var _options := {"out": "", "state": "calm", "scheme": "dark", "scale": "1", "tab": "0", "narrow": ""}


func _initialize() -> void:
	for argument in OS.get_cmdline_user_args():
		var parts := argument.trim_prefix("--").split("=", true, 1)
		if not _options.has(parts[0]):
			_refuse("There is no option %s." % argument)
			return
		_options[parts[0]] = parts[1] if parts.size() > 1 else "yes"
	if _options.out.is_empty() or not STATES.has(_options.state) or not SCHEMES.has(_options.scheme):
		_refuse("Give --out, a state of %s and a scheme of %s." % [", ".join(STATES), ", ".join(SCHEMES.keys())])
		return
	_draw_views()


func _refuse(why: String) -> void:
	printerr("look: ", why)
	quit(1)


func _draw_views() -> void:
	await process_frame
	var spikes: bool = _options.state == "spikes"
	var narrow: bool = not _options.narrow.is_empty()
	var scale := float(_options.scale)
	Engine.max_fps = CAP_FPS
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	root.size = Vector2i(Vector2(WINDOW) * scale)
	root.content_scale_factor = scale
	RenderingServer.set_default_clear_color(GROUND)
	var host := GubbinsHost.get_installed()
	host.motion = GubbinsHost.MOTION_REDUCED
	host.colour_scheme = SCHEMES[_options.scheme]

	var rows := GameRows.new()
	rows.values = PackedFloat64Array([5.8, 1.92, 0.41] if spikes else [0.62, 0.21, 0.08])
	GubbinsFigures.register_source(&"game", rows)

	var panel := GubbinsPanelView.new()
	panel.layout = _layout()
	panel.current_tab = int(_options.tab)
	panel.position = PANEL.position
	panel.size = Vector2(NARROW_PANEL if narrow else PANEL.size.x, PANEL.size.y)
	root.add_child(panel)
	var overlay := GubbinsOverlay.new()
	root.add_child(overlay)
	var view := GubbinsFindingsView.new()
	view.diagnosis = _diagnosis(COSTLY if spikes else {})
	view.position = FINDINGS.position
	view.size = Vector2(NARROW_FINDINGS if narrow else FINDINGS.size.x, FINDINGS.size.y)
	root.add_child(view)
	for frame in 2:
		await process_frame

	_script_frames(spikes)
	for window in range(1, WINDOWS + 1):
		view.diagnosis.evaluate(window * SECOND)
	var findings: Array = view.get_shown_findings()
	if spikes == findings.is_empty():
		_refuse("The state %s has %d findings." % [_options.state, findings.size()])
		return
	if spikes:
		view.select_finding(findings[0])
	for frame in SETTLE_FRAMES:
		await process_frame
	await _save_window("views", root)
	if spikes:
		view.copy_prompt(findings[0])
		for frame in SETTLE_FRAMES:
			await process_frame
		await _save_window("prompt", view.get_preview())
	GubbinsFigures.unregister_source(&"game")
	quit()


## The shipped layout, with the game's own rows at the end of its first tab.
func _layout() -> GubbinsLayout:
	var layout: GubbinsLayout = load("res://addons/gubbins/layouts/full.tres").duplicate(true)
	var first: GubbinsLayoutTab = layout.tabs[0]
	var items := first.items
	for id: StringName in GameRows.ROWS:
		items.append("game." + id)
	first.items = items
	return layout


## A diagnosis of the core rules over `values`, wherever this runs: a rule of one renderer or system counts here too.
func _diagnosis(values: Dictionary) -> GubbinsDiagnosis:
	var diagnosis := GubbinsDiagnosis.new()
	var metrics := GubbinsScriptedMetrics.new()
	metrics.values = values
	metrics.verdict = "Game logic: 9.4 of 20.7 ms" if not values.is_empty() else "Held by the frame cap at 60 FPS"
	diagnosis.metrics = metrics
	var rules: Array[GubbinsRule] = []
	for file in ResourceLoader.list_directory(RULES):
		var rule: GubbinsRule = load(RULES.path_join(file)).duplicate()
		rule.renderers = PackedStringArray()
		rule.platforms = PackedStringArray()
		rules.append(rule)
	diagnosis.rules = rules
	return diagnosis


## Gives the shared sampler, which every board reads, the frames of the state in place of this process's own.
func _script_frames(spikes: bool) -> void:
	var probes := GubbinsProbes.get_shared()
	var sampler := probes.acquire_sampler()
	for connection: Dictionary in sampler.get_incoming_connections():
		var from: Signal = connection.signal
		from.disconnect(connection.callable)
	sampler.clear()
	var random := RandomNumberGenerator.new()
	random.seed = SEED
	var now := Time.get_ticks_usec()
	for frame in FRAMES:
		var wave := sin(frame * 0.021)
		var physics := random.randi_range(280, 420)
		var process := random.randi_range(1_300, 1_700) + int(150.0 * wave)
		var draw := random.randi_range(900, 1_200)
		if spikes:
			physics = random.randi_range(1_500, 2_600)
			process = random.randi_range(7_600, 9_800) + int(1_300.0 * wave)
			draw = random.randi_range(4_700, 6_400)
			if frame >= HITCH_FIRST and (frame - HITCH_FIRST) % HITCH_EVERY == 0:
				process += random.randi_range(24_000, 42_000)
		sampler.mark(GubbinsSampler.MARK_PROCESS, now + physics)
		sampler.mark(GubbinsSampler.MARK_PRE_DRAW, now + physics + process)
		sampler.mark(GubbinsSampler.MARK_POST_DRAW, now + physics + process + draw)
		var work := physics + process + draw
		now += maxi(work, FRAME_USEC + random.randi_range(-60, 60))
		sampler.mark(GubbinsSampler.MARK_PHYSICS, now)


func _save_window(view: String, window: Window) -> void:
	await RenderingServer.frame_post_draw
	var path: String = _options.out.path_join(view + ".png")
	var error := window.get_texture().get_image().save_png(path)
	if error != OK:
		_refuse("The picture %s could not be written (%s)." % [path, error_string(error)])
