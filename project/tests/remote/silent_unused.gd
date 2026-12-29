## No game loads this script. It has a loop that waits, and it prints when something loads it after all.
extends Node

static var _was_loaded := _tell()


func wait_for_each_frame() -> void:
	while is_inside_tree():
		await get_tree().process_frame


static func _tell() -> bool:
	print("silent_unused.gd was loaded")
	return true
