## The game of tools/pitwall_reload_check.py: it has one object of each kind that a reload of code can disturb.
extends Node3D

const Ferry := preload("res://tests/remote/reload/ferry.gd")

signal rang

var ferry: Ferry = Ferry.new()
var heard := ""
## What the code says now, asked in each frame.
var said := ""
var load_kg := 0
var crew := 0
var depth := 0.0


func _ready() -> void:
	ferry.load_kg = 7
	ferry.mast.height = 5
	rang.connect(ferry.hear)
	$Ground.material_override.set_shader_parameter("strength", 0.25)


func _process(_delta: float) -> void:
	rang.emit()
	heard = ferry.heard
	said = ferry.say()
	load_kg = ferry.load_kg
	crew = ferry.crew
	depth = ferry.mast.sink()
