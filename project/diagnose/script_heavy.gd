## A script-heavy frame (CPU-SCRIPT-001): one script whose process step computes for half as long again as the host's
## process budget each frame, as a game's costly per-frame logic does.
extends "res://diagnose/proof_scene.gd"

## How far past the budget each frame's work goes, and the budget where the host gives none, in milliseconds.
const OVER_BUDGET := 1.5
const FALLBACK_BUDGET_MS := 4.0

var _work_usec := 0
## The result of the work, kept so it is never optimised away.
var _sum := 0.0


func _ready() -> void:
	_work_usec = roundi(budget(&"process_ms", FALLBACK_BUDGET_MS) * OVER_BUDGET * 1000.0)


func _process(_delta: float) -> void:
	var until := Time.get_ticks_usec() + _work_usec
	var step := 0
	while Time.get_ticks_usec() < until:
		for index in 256:
			_sum += sqrt(float(step * 256 + index))
		step += 1
