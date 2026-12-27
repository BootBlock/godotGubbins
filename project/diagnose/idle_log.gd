## Diagnostics that stay alive while their switch is off (CPU-LOG-002): nodes whose _process only asks whether to print.
extends "res://diagnose/proof_scene.gd"

const IdleTracer := preload("res://diagnose/idle_tracer.gd")

## One is enough for the rule, `log.idle_hooks > 0`; a few, as a trace on each enemy gives.
const TRACERS := 4


func _ready() -> void:
	for index in TRACERS:
		add_child(IdleTracer.new())
