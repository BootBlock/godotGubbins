## A game for the checks of Pitwall's tool `figures`: its player has numbers to watch.
##
## --flood=<n>: prints <n> lines in each frame, in three different texts.
## --slow: each 2 s, a frame takes 80 ms longer, in the cost scope `slow_work`.
## --player-goes: the player leaves for 3 s, again and again, and another one comes back.
## --secret: each second, prints an error with a private value.
extends Node

const SLOW_EACH_S := 2.0
const SLOW_MS := 80
const AWAY_S := 3.0
const PLAYER := preload("res://tests/remote/figures_player.gd")

var _lines := 0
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
		elif argument == "--secret":
			_tell_secrets()


func _process(delta: float) -> void:
	_age_s += delta
	for line: int in _lines:
		print("flood ", ["red", "green", "blue"][line % 3])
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
