## A tracer whose own _process does work, so the engine never calls the one of the script it extends.
extends "res://diagnose/idle_tracer.gd"

var frames := 0


func _process(_delta: float) -> void:
	frames += 1
