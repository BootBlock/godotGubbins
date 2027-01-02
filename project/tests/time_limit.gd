## Ends the game itself at the time in GUBBINS_ENDS_AT, in seconds since 1970. tools/time_limit.py sets it for each game that
## it starts, because a game that draws must not be ended from outside. Without the variable, this node goes at once.
extends Node

const VARIABLE := "GUBBINS_ENDS_AT"
const EXIT_CODE := 124

var _ends_at := 0.0


func _enter_tree() -> void:
	if not OS.has_environment(VARIABLE):
		queue_free()
		return
	_ends_at = OS.get_environment(VARIABLE).to_float()
	# Real time, also where the game is paused, slowed or runs at a fixed rate.
	get_tree().process_frame.connect(_look)


func _look() -> void:
	if Time.get_unix_time_from_system() >= _ends_at:
		get_tree().process_frame.disconnect(_look)
		print("The time limit of this game is over, so it ends itself.")
		get_tree().quit(EXIT_CODE)
