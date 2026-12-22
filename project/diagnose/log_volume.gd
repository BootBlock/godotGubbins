## A log that is always on (CPU-LOG-001): a message each frame, as a trace that somebody left in _process gives.
extends "res://diagnose/proof_scene.gd"

## Sized from the rule's threshold, `log.per_second > 20`: a message a frame at 30 frames a second is half as many
## again, so a slow second still crosses it.
const FRAME_RATE := 30


func _ready() -> void:
	hold_frame_rate(FRAME_RATE)


func _process(delta: float) -> void:
	print("log_volume: a frame of ", delta, " s")
