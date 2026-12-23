## A trace that nobody switched on: the engine calls _process each frame, and the check in it lets nothing be printed.
extends Node

@export var trace := false


func _process(delta: float) -> void:
	if trace:
		print("idle_tracer: ", name, " after ", delta, " s")
