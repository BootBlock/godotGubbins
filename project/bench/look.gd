## Draws every view of the suite over one fixed set of data and saves a picture of each: the panel, the overlay, the
## findings view and the prompt preview. Two looks, or one look before and after a change, are then compared on the same
## frames, findings and names. tools/look_pictures.py runs it, on a desktop that no screen shows.
##
## Run: godot --path project --script res://bench/look.gd -- --out=<folder> [--state=calm|spikes]
##     [--scheme=dark|light|high_contrast] [--scale=1] [--narrow] [--documents]
##
## The states: calm is a game that its frame cap holds at 60 frames a second with little work, and no finding; spikes is
## a game with too much work, hitches, findings and long names. The times of the frames, the values of the game's own rows and
## the figures that the findings are judged by are scripted. Every other figure (the memory, the draw calls, the time of
## the graphics card) is read from this process, so it differs a little from run to run.
##
## Pictures: views has every view, tab-1 and up the panel's other tabs, keyboard the panel with the focus after some
## presses of a key, last-row the keyboard at the panel's last stop, and prompt the prompt preview. With --documents they
## are those of the documents: views without the game's own rows, findings with the findings view alone, and prompt with a
## preview that is short enough to show its buttons.
extends SceneTree

const SCHEMES := {"dark": GubbinsHost.SCHEME_DARK, "light": GubbinsHost.SCHEME_LIGHT,
		"high_contrast": GubbinsHost.SCHEME_HIGH_CONTRAST}
const STATES: PackedStringArray = ["calm", "spikes"]
const RULES := "res://addons/gubbins/rules/core"
const LAYOUT := "res://addons/gubbins/layouts/full.tres"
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
## How much of the ground the picture of the findings view alone keeps around it, and how high the short preview is.
const DOCUMENT_EDGE := 8
const DOCUMENT_PREVIEW_HEIGHT := 900
const GROUND := Color(0.25, 0.3, 0.35)
const SECOND := 1_000_000
## The windows a diagnosis is given: enough for every rule used here to raise its finding.
const WINDOWS := 12
## The frames a view is given to show its last change.
const SETTLE_FRAMES := 40
const VERDICT_FRAMES := 210
## The frames a tab is given before its picture: its figures read at most once a second.
const TAB_FRAMES := 70
## How often the keyboard goes down for the first of its pictures, and the most it can for the last one.
const KEY_PRESSES := 4
const MOST_PRESSES := 100
## What both states are judged against.
const BUDGETS := {
	"budget.process_ms": 4.0,
	"budget.frame_ms": 16.67,
	"budget.draw_calls": 2000,
	"budget.draw_ms": 4.0,
	"budget.gpu_ms": 12.0,
	"budget.physics_ms": 4.0,
	"budget.nodes_processing": 1000,
	"budget.primitives": 2_000_000,
	"budget.machine_physical_free_bytes": 1_073_741_824.0,
	"budget.machine_commit_free_bytes": 2_147_483_648.0,
}
## What the findings of the state `spikes` come from, beside the scripted frames. Each id is one of the core rules', and no
## tab of the panel shows another value of it.
const COSTLY := {"log.per_second": 30.0, "log.per_frame": 0.5}
## The nodes that process in the state `spikes`, so the count of a finding is the count of the panel.
const PROCESSING_NODES := 1_500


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


## Gives the shared sampler, which every board reads, the frames of a state in place of this process's own.
class ScriptedFrames:
	var _spikes: bool
	var _sampler: GubbinsSampler
	var _own_connections: Array[Dictionary]
	var _random := RandomNumberGenerator.new()
	var _now := Time.get_ticks_usec()
	var _frame := 0

	func _init(spikes: bool) -> void:
		_spikes = spikes
		_random.seed = SEED
		_sampler = GubbinsProbes.get_shared().acquire_sampler()
		_own_connections = _sampler.get_incoming_connections()
		for connection: Dictionary in _own_connections:
			var from: Signal = connection.signal
			from.disconnect(connection.callable)
		_sampler.clear()

	func mark_next() -> void:
		var wave := sin(_frame * 0.021)
		var physics := _random.randi_range(280, 420)
		var process := _random.randi_range(1_300, 1_700) + int(150.0 * wave)
		var draw := _random.randi_range(900, 1_200)
		if _spikes:
			physics = _random.randi_range(1_500, 2_600)
			process = _random.randi_range(7_600, 9_800) + int(1_300.0 * wave)
			draw = _random.randi_range(4_700, 6_400)
			if _frame >= HITCH_FIRST and (_frame - HITCH_FIRST) % HITCH_EVERY == 0:
				process += _random.randi_range(24_000, 42_000)
		mark(physics, process, draw, maxi(physics + process + draw, FRAME_USEC + _random.randi_range(-60, 60)))

	## Gives the sampler one frame of these times, in microseconds.
	func mark(physics: int, process: int, draw: int, whole: int) -> void:
		_sampler.mark(GubbinsSampler.MARK_PROCESS, _now + physics)
		_sampler.mark(GubbinsSampler.MARK_PRE_DRAW, _now + physics + process)
		_sampler.mark(GubbinsSampler.MARK_POST_DRAW, _now + physics + process + draw)
		_now += whole
		_sampler.mark(GubbinsSampler.MARK_PHYSICS, _now)
		_frame += 1

	## The times of the frames so far, by the ids of the rules.
	func measured() -> Dictionary:
		return {
			"frame.mean": _sampler.get_mean(GubbinsSampler.PART_FRAME),
			"frame.worst": _sampler.get_worst(GubbinsSampler.PART_FRAME),
			"process.mean": _sampler.get_mean(GubbinsSampler.PART_PROCESS),
			"process.p99": _sampler.get_percentile(GubbinsSampler.PART_PROCESS, 0.99),
			"draw.mean": _sampler.get_mean(GubbinsSampler.PART_DRAW),
			"physics.mean": _sampler.get_mean(GubbinsSampler.PART_PHYSICS),
		}

	## Gives the sampler its own frames back.
	func end() -> void:
		for connection: Dictionary in _own_connections:
			var from: Signal = connection.signal
			from.connect(connection.callable)
		GubbinsProbes.get_shared().release_sampler()


var _options := {"out": "", "state": "calm", "scheme": "dark", "scale": "1", "narrow": "", "documents": ""}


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
	var documents: bool = not _options.documents.is_empty()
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
	panel.layout = load(LAYOUT) if documents else _layout()
	panel.position = PANEL.position
	panel.size = Vector2(NARROW_PANEL if narrow else PANEL.size.x, PANEL.size.y)
	root.add_child(panel)
	var overlay := GubbinsOverlay.new()
	root.add_child(overlay)
	var view := GubbinsFindingsView.new()
	var metrics := GubbinsScriptedMetrics.new()
	view.diagnosis = _diagnosis(metrics)
	view.position = FINDINGS.position
	view.size = Vector2(NARROW_FINDINGS if narrow else FINDINGS.size.x, FINDINGS.size.y)
	root.add_child(view)
	for frame in 2:
		await process_frame

	var frames := ScriptedFrames.new(spikes)
	for frame in FRAMES:
		frames.mark_next()
	if spikes:
		_add_busy_nodes()
		metrics.values = metrics.values.merged(COSTLY, true).merged(frames.measured(), true)
		metrics.values["nodes_processing"] = PROCESSING_NODES
	metrics.verdict = _verdict(frames.measured()) if spikes else "Held by the frame cap at %d FPS" % CAP_FPS
	for window in range(1, WINDOWS + 1):
		view.diagnosis.evaluate(window * SECOND)
	var findings: Array = view.get_shown_findings()
	if spikes == findings.is_empty():
		_refuse("The state %s has %d findings." % [_options.state, findings.size()])
		return
	if spikes:
		view.select_finding(findings[0])
	# The verdict on what bounds the frame needs 2.5 seconds of frames while the panel is open.
	await _run_frames(frames, VERDICT_FRAMES)
	await _save_window("views", root)
	if documents:
		await _save_window("findings", root, Rect2i(view.get_global_rect()).grow(DOCUMENT_EDGE))
	else:
		await _draw_panel(panel, frames)
	if spikes:
		view.copy_prompt(findings[0])
		if documents:
			view.get_preview().size.y = DOCUMENT_PREVIEW_HEIGHT
		for frame in SETTLE_FRAMES:
			await process_frame
		await _save_window("prompt", view.get_preview())
	GubbinsFigures.unregister_source(&"game")
	frames.end()
	quit()


## Takes a picture of each further tab of `panel`, and two of the keyboard in its first one.
func _draw_panel(panel: GubbinsPanelView, frames: ScriptedFrames) -> void:
	for tab in range(1, panel.get_tab_count()):
		panel.current_tab = tab
		await _run_frames(frames, TAB_FRAMES)
		await _save_window("tab-%d" % tab, root)
	panel.current_tab = 0
	await _run_frames(frames, TAB_FRAMES)
	panel.grab_focus()
	await _press_down(KEY_PRESSES)
	await _save_window("keyboard", root)
	await _press_down(MOST_PRESSES)
	await _save_window("last-row", root)
	panel.release_focus()


## Gives the sampler `count` frames, one in each frame of this process.
func _run_frames(frames: ScriptedFrames, count: int) -> void:
	for frame in count:
		frames.mark_next()
		await process_frame


## Presses the key that goes down `times` times, and gives the views a frame to show it.
func _press_down(times: int) -> void:
	for press in times:
		for pressed: bool in [true, false]:
			var key := InputEventAction.new()
			key.action = &"ui_down"
			key.pressed = pressed
			root.push_input(key)
	await process_frame


## The shipped layout, with the game's own rows at the end of its first tab.
func _layout() -> GubbinsLayout:
	var layout: GubbinsLayout = load(LAYOUT).duplicate(true)
	var first: GubbinsLayoutTab = layout.tabs[0]
	var items := first.items
	for id: StringName in GameRows.ROWS:
		items.append("game/" + id)
	first.items = items
	return layout


## Adds nodes with a process step that does nothing.
func _add_busy_nodes() -> void:
	var script := GDScript.new()
	script.source_code = "extends Node\n\n\nfunc _process(_delta: float) -> void:\n\tpass\n"
	script.reload()
	for index in PROCESSING_NODES:
		var node := Node.new()
		node.set_script(script)
		root.add_child(node)


## What bounds the frame, in the words that the panel uses.
func _verdict(measured: Dictionary) -> String:
	return "Game logic: %.1f of %.1f ms" % [measured["process.mean"], measured["frame.mean"]]


## A diagnosis of the core rules over `metrics`, wherever this runs: a rule of one renderer or system counts here too.
func _diagnosis(metrics: GubbinsScriptedMetrics) -> GubbinsDiagnosis:
	var diagnosis := GubbinsDiagnosis.new()
	# A rule loads only where each figure that it names exists, and a value of NAN is one that nobody measured.
	var known := {}
	for id: String in GubbinsFigureReader.get_known_ids():
		known[id] = NAN
	known.merge(BUDGETS, true)
	metrics.values = known
	diagnosis.metrics = metrics
	var rules: Array[GubbinsRule] = []
	for file in ResourceLoader.list_directory(RULES):
		var rule: GubbinsRule = load(RULES.path_join(file)).duplicate()
		rule.renderers = PackedStringArray()
		rule.platforms = PackedStringArray()
		rules.append(rule)
	diagnosis.rules = rules
	return diagnosis


## Saves what `window` shows, or only its part `part` where that has a size.
func _save_window(view: String, window: Window, part := Rect2i()) -> void:
	await RenderingServer.frame_post_draw
	var path: String = _options.out.path_join(view + ".png")
	var image := window.get_texture().get_image()
	if part.has_area():
		image = image.get_region(part)
	var error := image.save_png(path)
	if error != OK:
		_refuse("The picture %s could not be written (%s)." % [path, error_string(error)])
