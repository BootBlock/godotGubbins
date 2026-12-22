## Branchy, stateful logic over many small objects (native C++): foragers that each rest, search and carry by rules of
## their own, with a random number generator each, and whose stores the game's own logic reads on the same frame. Typed,
## with no engine call: what is left is the interpreter's own work.
extends "res://diagnose/proof_scene.gd"


## One forager: a small object with a state and a few numbers.
class Forager extends RefCounted:
	enum State { REST, SEARCH, CARRY }

	var state := State.REST
	var energy := 1.0
	var carried := 0.0
	var wait := 0.0
	var random := 1

	## Moves its rules on by `step` seconds, and gives what it brought home.
	func live(step: float) -> float:
		random = (random * 1103515245 + 12345) & 0x7fffffff
		var luck := float(random % 1000) * 0.001
		wait -= step
		match state:
			State.REST:
				energy = minf(energy + step * 0.5, 1.0)
				if energy >= 1.0 and wait <= 0.0:
					state = State.SEARCH
					wait = 0.5 + luck
			State.SEARCH:
				energy -= step * 0.1
				if luck > 0.98:
					carried = luck
					state = State.CARRY
				elif energy < 0.2:
					state = State.REST
			State.CARRY:
				energy -= step * 0.2 * carried
				if wait <= 0.0:
					var brought := carried
					carried = 0.0
					wait = 1.0
					state = State.REST if energy < 0.5 else State.SEARCH
					return brought
		return 0.0


const FORAGERS := 2000
## The store that the nest eats from, and what it eats a second.
const HUNGRY_BELOW := 5.0
const EATEN := 20.0

var _foragers: Array[Forager] = []
var _store := 50.0
## Whether the nest is hungry: the game's own logic, from this frame's store.
var hungry := false


func _ready() -> void:
	add_camera(Vector3(0, 3, 6), Vector3.ZERO)
	for index in FORAGERS:
		var forager := Forager.new()
		forager.random = index * 7919 + 1
		forager.wait = float(index % 10) * 0.1
		_foragers.append(forager)


func _process(delta: float) -> void:
	GubbinsScope.begin(&"foragers.live")
	GubbinsScope.elements(FORAGERS)
	for forager in _foragers:
		_store += forager.live(delta)
	GubbinsScope.end_with(_store)
	_store = maxf(_store - EATEN * delta, 0.0)
	hungry = _store < HUNGRY_BELOW
