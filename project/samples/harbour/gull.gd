## One gull of the flock that `--gulls` lets in. Each has a process step of its own, which is the planted fault: together
## they are more than the budget of nodes that process.
extends Node2D

const TURN_S := 3.0


func _process(delta: float) -> void:
	rotation += delta * TAU / TURN_S
