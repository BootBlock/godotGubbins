## A game for the checks of Pitwall's tool `figures`: its player has numbers to watch.
##
## --flood=<n>: prints <n> lines in each frame, in three different texts. On a disk that takes long for each line, a frame has fewer.
## --slow: each 2 s, a frame takes 80 ms longer, in the cost scope `slow_work`.
## --player-goes: the player leaves for 3 s, again and again, and another one comes back.
## --panel: shows Redline's panel.
## --secret: each second, prints an error with a private value.
extends Node

const SLOW_EACH_S := 2.0
const SLOW_MS := 80
## What the lines of one frame take at most, so that the game answers on every disk.
const MOST_FLOOD_USEC := 50_000
const AWAY_S := 3.0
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

var _panel: GubbinsPanelView = null
var _lines := 0
## The lines that the flood printed.
var lines_told := 0
var _next_slow_s := INF
var _age_s := 0.0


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
		GubbinsScope.begin(&"slow_work")
		OS.delay_msec(SLOW_MS)
		GubbinsScope.end()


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
