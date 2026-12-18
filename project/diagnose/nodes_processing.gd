## Too many nodes processing (CPU-NODES-001): a tenth more nodes than the host's budget, each with a process step of
## its own that does nothing, as a game of many small scripted nodes has.
extends "res://diagnose/proof_scene.gd"

const Ticker := preload("res://diagnose/ticker.gd")
## How far past the budget the scene goes, and the budget where the host gives none.
const OVER_BUDGET := 1.1
const FALLBACK_BUDGET := 1000.0


func _ready() -> void:
	for index in ceili(budget(&"nodes_processing", FALLBACK_BUDGET) * OVER_BUDGET):
		add_child(Ticker.new())
