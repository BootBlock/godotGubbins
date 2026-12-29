## A game for the check of watch_memory.gd. What it does with its memory is `kind`, in each second of the game's time.
extends Node

enum Kind { LEVEL, LEAKS, CACHE_ONCE, HIDDEN_LIST, LEAVES }

const A_SECOND := 20
const CACHE_FULL := 100
## Many lists that come and go: by chance, some of them have more each time that somebody looks.
const BUSY_LISTS := 300

@export var kind := Kind.LEVEL

var _log: Array[Dictionary] = []
var _busy: Array[Array] = []
var _cache := {}
## Lists that hold each other: a reader without a limit never comes back.
var _squad: Array[Dictionary] = []
var _of_a_part := {"part": {"events": []}}
var _passed := 0.0
var _lost: Array[int] = []


func _ready() -> void:
	seed(1) # The same coming and going in each run.
	if kind == Kind.HIDDEN_LIST:
		for unit in 1000:
			_squad.append({"squad": _squad})


func _process(delta: float) -> void:
	_passed += delta
	# The usual coming and going, which is no growth.
	_busy.resize(BUSY_LISTS)
	for list in _busy:
		list.resize(randi_range(0, 50))
	for shot in get_children():
		shot.free()
	for shot in randi_range(0, 50):
		add_child(Node.new())
	if _passed < 1.0 / A_SECOND:
		return
	_passed -= 1.0 / A_SECOND
	match kind:
		Kind.LEAKS:
			_log.append({"at": Time.get_ticks_msec(), "text": "hit " + str(_log.size())})
			if _log.size() % 5 == 0:
				_lost.append(Node2D.new().get_instance_id())
		Kind.CACHE_ONCE:
			if _cache.size() < CACHE_FULL:
				_cache[_cache.size()] = PackedByteArray()
				_cache[_cache.size() - 1].resize(10_000)
		Kind.HIDDEN_LIST:
			_of_a_part["part"]["events"].append(_passed)
		Kind.LEAVES:
			if Engine.get_process_frames() > 100:
				get_tree().quit()


func _exit_tree() -> void:
	for id in _lost:
		instance_from_id(id).free()
