## A small game for `compare` in tools/pitwall_check.py. It pauses itself as it starts, so its ticks are the steps of a
## record that was begun before the first one. A boat gains speed up to a limit that is too low.
## Arguments after --: --corrected for the right limit, which first shows in tick 33.
## --noise for a number that is random from tick 20 on. --120 for 120 physics steps a second.
## --no-pause for a game that runs at once.
extends Node

const GAIN := 0.125

var tick := 0
var speed := 0.0
var way := 0.0
var gear := 0
var noise := 0.0
var limit := 4.0
var _is_noisy := false


func _ready() -> void:
	var arguments := OS.get_cmdline_user_args()
	if "--corrected" in arguments:
		limit = 6.0
	if "--120" in arguments:
		Engine.physics_ticks_per_second = 120
	_is_noisy = "--noise" in arguments
	get_tree().paused = "--no-pause" not in arguments


func _physics_process(_delta: float) -> void:
	tick += 1
	speed = minf(speed + GAIN, limit)
	way += speed
	gear = int(speed)
	if _is_noisy and tick >= 20:
		noise = 1.0 + randf()
