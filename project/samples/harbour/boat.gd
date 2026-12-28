## A boat of the harbour. It sails along its course until it is moored.
extends Node2D

## In pixels a second.
@export var speed := 60.0
@export var course := Vector2.ZERO


func _physics_process(delta: float) -> void:
	if not is_in_group(&"moored"):
		position += course * speed * delta
