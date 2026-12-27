## A trace of the physics steps that a variable keeps quiet: it prints while the variable is off.
extends Node

var quiet := true


func _physics_process(delta: float) -> void:
	if quiet:
		return
	print("quiet_step: a step of ", delta, " s")
