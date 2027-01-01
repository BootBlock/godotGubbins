## A node with the numbers that the checks of Pitwall's tool `figures` watch.
extends Node

## Falls from 100 to 0 in each `CYCLE_S`, and is below 10 for a tenth of that.
const CYCLE_S := 4.0

var health: float:
	get:
		return 100.0 - fmod(_age_s, CYCLE_S) / CYCLE_S * 100.0
## Another value in each frame.
var flip := 0
var always := 1
var _age_s := 0.0


func _process(delta: float) -> void:
	_age_s += delta
	flip = 1 - flip
