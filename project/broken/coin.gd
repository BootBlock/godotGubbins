## A coin to collect: it spins and bobs where it was placed.
extends Node3D

const SPIN_RADIANS_PER_SECOND := 2.4
const BOB_HEIGHT := 0.15
const BOB_RATE := 3.0

var _rest_y := 0.0
var _phase := 0.0


func _ready() -> void:
	_rest_y = position.y
	_phase = position.x * 0.37 + position.z * 0.61


func _process(delta: float) -> void:
	rotate_y(SPIN_RADIANS_PER_SECOND * delta)
	_phase += BOB_RATE * delta
	position.y = _rest_y + sin(_phase) * BOB_HEIGHT
