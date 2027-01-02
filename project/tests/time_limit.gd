## Ends the game itself at the time in GUBBINS_ENDS_AT, in seconds since 1970. tools/time_limit.py sets it for each game that
## it starts, because a game that draws must not be ended from outside. This node goes at once, so a check sees no node of it.
extends Node

const VARIABLE := "GUBBINS_ENDS_AT"
const EXIT_CODE := 124
## How much later a game without a window ends. It can have started games that draw, and its end would stop those.
const WITHOUT_WINDOW_MORE_S := 10.0


class Limit extends RefCounted:
	var ends_at := 0.0

	func look() -> void:
		# Real time, also where the game is paused, slowed or runs at a fixed rate.
		if Time.get_unix_time_from_system() < ends_at:
			return
		var tree := Engine.get_main_loop() as SceneTree
		tree.process_frame.disconnect(look)
		print("The time limit of this game is over, so it ends itself.")
		tree.quit(EXIT_CODE)


func _enter_tree() -> void:
	if OS.has_environment(VARIABLE):
		var limit := Limit.new()
		limit.ends_at = OS.get_environment(VARIABLE).to_float()
		if DisplayServer.get_name() == "headless":
			limit.ends_at += WITHOUT_WINDOW_MORE_S
		# The signal does not keep it.
		get_tree().set_meta(&"time_limit", limit)
		get_tree().process_frame.connect(limit.look)
	queue_free()
