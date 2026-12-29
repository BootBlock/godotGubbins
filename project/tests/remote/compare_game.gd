## A small game for `compare` and the option `paused` in tools/pitwall_check.py. A boat gains speed up to a limit that is
## too low. Held before its first physics step, its ticks are the steps of a record.
## Arguments after --: --corrected for the right limit, which first shows in tick 33.
## --noise for a number that is random from tick 20 on. --120 for 120 physics steps a second.
## --crash ends the program in tick 70. --own-pause pauses it as it gets ready, --ends-pause ends a pause then, and --no-pause ends each one in the next frame.
extends Node

const GAIN := 0.125

var tick := 0
var frames := 0
var speed := 0.0
var way := 0.0
var gear := 0
var noise := 0.0
## Taken as the engine makes the scene, before any node is in the tree.
var early := randf()
var limit := 4.0
var _is_noisy := false
var _ends_each_pause := false
var _crashes := false


func _ready() -> void:
	var arguments := OS.get_cmdline_user_args()
	if "--corrected" in arguments:
		limit = 6.0
	if "--120" in arguments:
		Engine.physics_ticks_per_second = 120
	_is_noisy = "--noise" in arguments
	if "--own-pause" in arguments:
		get_tree().paused = true
	if "--ends-pause" in arguments:
		get_tree().paused = false
	_crashes = "--crash" in arguments
	_ends_each_pause = "--no-pause" in arguments
	if _ends_each_pause:
		process_mode = PROCESS_MODE_ALWAYS


func _process(_delta: float) -> void:
	frames += 1
	if _ends_each_pause:
		get_tree().paused = false


func _physics_process(_delta: float) -> void:
	tick += 1
	speed = minf(speed + GAIN, limit)
	way += speed
	gear = int(speed)
	if _crashes and tick == 70:
		OS.crash("The boat sinks.")
	if _is_noisy and tick >= 20:
		noise = 1.0 + randf()
