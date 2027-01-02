## A game for the checks of a watch on the budgets: it has figures that are over their budget all the time, in short spells,
## and never.
##
## Once, it changes its graphics tier. The key N makes the host say that the game is not to be judged, S slows the game, and R
## registers another source of figures.
##
## --tier=<name>: it begins with this tier, and the key T changes it. --cap=<n>: at most <n> frames a second. --work=<n>: the
## scripts take <n> ms in each frame. --low-processor: the engine draws only what changes, and something always does. --end=<quit|crash|hang>: what the game does ENDS_S after its start. Its node Fading
## goes before that.
extends Node

const FRAMES_A_SECOND := 60
## Long enough for a row of the watch, and too short for a break.
const SPELL_S := 0.9
const SPELL_ORPHANS := 600
const TIER_CHANGES_S := 12.0
## Long enough for a verdict.
const ENDS_S := 5.0
const FADES_S := 3.0

## What the host tells of the budgets. No tier is `default`, so a figure that only one tier has loses its budget with it.
const TIERS: Dictionary = {
	&"counts": {
		&"nodes": 1,
	},
	&"small": {
		&"static_memory_bytes": 1000,
		&"objects": 1,
		&"resources": 1_000_000,
		&"nodes": 1_000_000,
		&"ai_ms": 2.0,
		&"orphan_nodes": 500,
		&"frame_ms": 16.67,
		&"fps": 60.0,
		&"gpu_ms": 4.0,
		&"video_memory_bytes": 1_000_000_000,
	},
	&"large": {
		&"navigation_maps": 1000,
		&"static_memory_bytes": 1000,
		&"objects": 1_000_000_000,
		&"nodes": 1_000_000,
		&"ai_ms": 2.0,
		&"orphan_nodes": 500,
		&"frame_ms": 16.67,
		&"fps": 60.0,
		&"gpu_ms": 4.0,
	},
}


class Host extends GubbinsHost:
	var tier := &"small"
	var is_film := false

	func _tier_name() -> StringName:
		return tier

	func _measures_play() -> bool:
		return not is_film


## The tier that the host names now.
var tier: StringName:
	get:
		return _host.tier
## Two rows of the game's own with one budget, and only the second one is over it.
class AiSource extends GubbinsSource:
	const TIMES: Dictionary = { &"path": 1.0, &"think": 9.0 }

	func _get_rows() -> Array[GubbinsRowSpec]:
		var rows: Array[GubbinsRowSpec] = []
		for id: StringName in TIMES:
			var row := GubbinsRowSpec.new()
			row.id = id
			row.label_key = id
			row.unit = GubbinsRowSpec.UNIT_MILLISECONDS
			row.budget_figure = &"ai_ms"
			rows.push_back(row)
		return rows

	func _sample(_now_usec: int) -> PackedFloat64Array:
		return PackedFloat64Array(TIMES.values())


## For the changes of an experiment.
var speed := 5.0

var _host := Host.new()
var _orphans: Array[Node] = []
var _work_ms := 0
var _changes_by_key := false
var _changing: ColorRect


func _ready() -> void:
	Engine.max_fps = FRAMES_A_SECOND
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--cap="):
			Engine.max_fps = argument.get_slice("=", 1).to_int()
		elif argument.begins_with("--tier="):
			_host.tier = StringName(argument.get_slice("=", 1))
			_changes_by_key = true
		elif argument.begins_with("--work="):
			_work_ms = argument.get_slice("=", 1).to_int()
		elif argument == "--low-processor":
			OS.low_processor_usage_mode = true
			_changing = ColorRect.new()
			_changing.size = Vector2(100, 100)
			add_child(_changing)
		elif argument.begins_with("--end="):
			get_tree().create_timer(ENDS_S).timeout.connect(_end.bind(argument.get_slice("=", 1)))
			var fading := Node.new()
			fading.name = &"Fading"
			add_child(fading)
			get_tree().create_timer(FADES_S).timeout.connect(fading.queue_free)
	_host.budgets = GubbinsBudget.new()
	_host.budgets.tiers = TIERS
	GubbinsHost.install(_host)
	GubbinsFigures.register_source(&"ai", AiSource.new())
	_come_in_spells()
	if not _changes_by_key:
		await get_tree().create_timer(TIER_CHANGES_S).timeout
		_change_tier()


func _change_tier() -> void:
	_host.tier = &"large"
	_host.notify_changed()


func _process(_delta: float) -> void:
	if _work_ms > 0:
		OS.delay_msec(_work_ms)
	if _changing != null:
		_changing.color.r = fmod(_changing.color.r + 0.1, 1.0)


func _end(how: String) -> void:
	match how:
		"quit":
			# No frame comes after this line of the log.
			push_error("The last words.")
			get_tree().quit()
		"crash":
			OS.crash("A planned crash.")
		"hang":
			while true:
				OS.delay_msec(100)


func _exit_tree() -> void:
	_free_orphans()
	GubbinsFigures.unregister_source(&"ai")
	GubbinsFigures.unregister_source(&"late")
	GubbinsHost.install(null)


func _unhandled_key_input(event: InputEvent) -> void:
	var key := event as InputEventKey
	if not key.pressed:
		return
	match key.physical_keycode:
		KEY_N:
			_host.is_film = not _host.is_film
		KEY_T:
			_change_tier()
		KEY_R:
			GubbinsFigures.register_source(&"late", AiSource.new())
		KEY_S:
			Engine.time_scale = 0.5 if Engine.time_scale == 1.0 else 1.0


func _come_in_spells() -> void:
	while true:
		await get_tree().create_timer(SPELL_S).timeout
		for index: int in SPELL_ORPHANS:
			_orphans.push_back(Node.new())
		await get_tree().create_timer(SPELL_S).timeout
		_free_orphans()


func _free_orphans() -> void:
	for orphan: Node in _orphans:
		orphan.free()
	_orphans.clear()
