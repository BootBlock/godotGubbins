## The small game that the guides of Pitwall look at (addons/gubbins/skills/pitwall). It has three faults on purpose: it
## looks for a node by an old name, one boat has no course, so the harbour never closes, and the lantern has a loose contact. Arguments after --: --stuck stops the main thread for good, and
## --crash ends the program, both after two seconds, so that a slow computer has told of the start before. --gulls lets in
## a flock that is too large for the budget of nodes that process.
extends Node2D

signal boat_arrived(boat: Node2D)

const TICKS_BEFORE_FAULT := 120
const Gull := preload("res://samples/harbour/gull.gd")
const GULLS := 1100

@export var quay_x := 400.0

var harbour_master := {"name": "Ada", "password": "swordfish"}
var arrivals := 0
var rings := 0

var _ticks := 0


func _ready() -> void:
	print("The harbour opens.")
	boat_arrived.connect(_on_boat_arrived)
	($Bell as Button).pressed.connect(_ring)
	_close_when_all_are_in()
	if "--gulls" in OS.get_cmdline_user_args():
		_let_the_gulls_in()
	_light_the_lamp()


func _physics_process(_delta: float) -> void:
	_ticks += 1
	for boat: Node2D in $Boats.get_children():
		if boat.position.x >= quay_x and not boat.is_in_group(&"moored"):
			boat.add_to_group(&"moored")
			boat_arrived.emit(boat)
	if _ticks == TICKS_BEFORE_FAULT:
		_do_planted_fault()


func _let_the_gulls_in() -> void:
	var flock := Node2D.new()
	flock.name = "Gulls"
	for _index in GULLS:
		flock.add_child(Gull.new())
	add_child(flock)


func _light_the_lamp() -> void:
	var lamp := get_node("Pier/Lamp") as Polygon2D
	lamp.color = Color.GOLD


func _close_when_all_are_in() -> void:
	while arrivals < $Boats.get_child_count():
		await boat_arrived
	print("The harbour closes.")


func _on_boat_arrived(boat: Node2D) -> void:
	arrivals += 1
	print(boat.name, " is at the quay.")


func _ring() -> void:
	rings += 1
	print("The bell rings.")


func _do_planted_fault() -> void:
	var arguments := OS.get_cmdline_user_args()
	if "--stuck" in arguments:
		while true:
			OS.delay_msec(100)
	if "--crash" in arguments:
		OS.crash("The harbour sinks.")
