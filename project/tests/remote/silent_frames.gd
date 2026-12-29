## A function that waits for the next frame, for the argument --loop of silent_game.gd.
class_name SilentFrames
extends RefCounted


static func next(tree: SceneTree) -> void:
	# One frame, in a loop as a helper has it that looks at something in each.
	for frame in 1:
		await tree.process_frame
