## A log that is always on (CPU-LOG-001): 30 messages a second, as a trace that somebody left in the _process of a game
## at 30 frames a second gives.
extends "res://diagnose/proof_scene.gd"

## Sized from the rule's threshold, `log.per_second > 20`: half as many again.
const PER_SECOND := 30.0


func _ready() -> void:
	cause_each(PER_SECOND, _log)


func _log() -> void:
	print("log_volume: frame ", Engine.get_process_frames())
