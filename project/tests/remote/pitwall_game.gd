## A small game for tools/pitwall_check.py, which starts it through the pitwall program. It says who it is, plants an
## error, counts its physics frames, and hangs or crashes where its arguments ask for that.
## Arguments after --: --hang and --crash.
extends Node

const TICKS_BEFORE_FAULT := 5

var _ticks := 0


func _ready() -> void:
	print("process ", OS.get_process_id(), " arguments ", " ".join(OS.get_cmdline_user_args()))
	_plant_script_error([])


func _physics_process(_delta: float) -> void:
	_ticks += 1
	print("tick ", _ticks)
	if _ticks != TICKS_BEFORE_FAULT:
		return
	var arguments := OS.get_cmdline_user_args()
	if "--hang" in arguments:
		while true:
			OS.delay_msec(100)
	if "--crash" in arguments:
		OS.crash("planted crash")


func _plant_script_error(empty: Array) -> void:
	print(empty[3])
