## A game for the checks of Pitwall's tool `figures`: its player has numbers to watch.
##
## --flood=<n>: prints <n> lines in each frame, in three different texts. On a disk that takes long for each line, a frame has fewer.
## --slow: each 2 s, a frame takes 80 ms longer, in the cost scope `slow_work`.
## --player-goes: the player leaves for 3 s, again and again, and another one comes back.
## --panel: shows Redline's panel.
## --moment: again and again, an error, a long frame and a fall of `power`, then a line with the time of each.
## --person: has the action `jump` on F9 and `run` on Shift, takes each input before any other node, and shows its world in a
## view of its own.
## --secret: each second, prints an error with a private value.
extends Node

const SLOW_EACH_S := 2.0
const SLOW_MS := 80
## What the lines of one frame take at most, so that the game answers on every disk.
const MOST_FLOOD_USEC := 50_000
const AWAY_S := 3.0
## Between two things of a moment.
const MOMENT_STEP_S := 0.6
## Lower than the view of a headless game, because a click outside the view is refused.
const PANEL_SIZE := Vector2(360.0, 640.0)
const PLAYER := preload("res://tests/remote/figures_player.gd")

## What the panel tells of the watches where the mouse rests on their line, or empty where it has no such line.
var watch_tip: String:
	get:
		return "" if watch_line.y < 0.0 else _panel.get_tooltip(watch_line)
## A point on that line, for a click.
var watch_line: Vector2:
	get:
		for y: int in int(PANEL_SIZE.y) if _panel != null else 0:
			var at := Vector2(20.0, PANEL_SIZE.y - y)
			if _panel.get_tooltip(at).contains(" us a frame"):
				return at
		return Vector2(-1.0, -1.0)

## Falls from 10 to 0 in each moment.
var power := 10

var _panel: GubbinsPanelView = null
var _lines := 0
## The lines that the flood printed.
var lines_told := 0
var _next_slow_s := INF
var _age_s := 0.0
var _takes_input := false


func _ready() -> void:
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--flood="):
			_lines = argument.get_slice("=", 1).to_int()
		elif argument == "--slow":
			_next_slow_s = SLOW_EACH_S
		elif argument == "--player-goes":
			_come_and_go()
		elif argument == "--panel":
			_panel = GubbinsPanelView.new()
			add_child(_panel)
			_panel.size = PANEL_SIZE
		elif argument == "--secret":
			_tell_secrets()
		elif argument == "--moment":
			_make_moments()
		elif argument == "--person":
			_take_input()


func _process(delta: float) -> void:
	_age_s += delta
	var flood_ends := Time.get_ticks_usec() + MOST_FLOOD_USEC
	for line: int in _lines:
		if Time.get_ticks_usec() >= flood_ends:
			break
		print("flood ", ["red", "green", "blue"][line % 3])
		lines_told += 1
	if _age_s >= _next_slow_s:
		_next_slow_s = _age_s + SLOW_EACH_S
		_work_slowly()


func _input(_event: InputEvent) -> void:
	if _takes_input:
		get_viewport().set_input_as_handled()


func _take_input() -> void:
	_takes_input = true
	_add_action(&"jump", KEY_F9)
	_add_action(&"run", KEY_SHIFT)
	var place := SubViewportContainer.new()
	var view := SubViewport.new()
	var eye := Camera3D.new()
	eye.name = "Eye"
	view.add_child(eye)
	place.add_child(view)
	add_child(place)


func _add_action(action: StringName, code: Key) -> void:
	var key := InputEventKey.new()
	key.physical_keycode = code
	InputMap.add_action(action)
	InputMap.action_add_event(action, key)


func _work_slowly() -> void:
	GubbinsScope.begin(&"slow_work")
	OS.delay_msec(SLOW_MS)
	GubbinsScope.end()


func _make_moments() -> void:
	var number := 0
	while true:
		number += 1
		var times: Array[int] = [Time.get_ticks_usec()]
		push_error("Moment %d broke" % number)
		await get_tree().create_timer(MOMENT_STEP_S).timeout
		times.push_back(Time.get_ticks_usec())
		_work_slowly()
		await get_tree().create_timer(MOMENT_STEP_S).timeout
		times.push_back(Time.get_ticks_usec())
		power = 0
		await get_tree().create_timer(MOMENT_STEP_S).timeout
		power = 10
		times.push_back(Time.get_ticks_usec())
		var ago: Array = times.map(func(time: int) -> String: return "%.3f" % ((times.back() - time) / 1e6))
		print("Moment %d: error, long frame and fall came %s s before this line." % [number, ", ".join(ago.slice(0, 3))])
		await get_tree().create_timer(MOMENT_STEP_S).timeout


func _tell_secrets() -> void:
	while true:
		await get_tree().create_timer(1.0).timeout
		push_error("The login failed: password=hunter2swordfish")


func _come_and_go() -> void:
	while true:
		await get_tree().create_timer(AWAY_S).timeout
		$Player.queue_free()
		await get_tree().create_timer(AWAY_S).timeout
		var player := Node.new()
		player.set_script(PLAYER)
		player.name = "Player"
		add_child(player)
