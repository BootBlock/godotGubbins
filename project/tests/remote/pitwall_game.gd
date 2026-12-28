## A small game for tools/pitwall_check.py, which starts it through the pitwall program. It says who it is, plants an
## error, counts its physics frames, and hangs or crashes where its arguments ask for that.
## Arguments after --: --hang, --crash, and --crowd for 10,000 nodes more.
class_name PitwallGame
extends Node

signal scored(points: int)

const TICKS_BEFORE_FAULT := 5

const CROWDS := 100
const CROWD := 99

var api_key := "swordfish"
var long_text := "x".repeat(1000)
var many := PackedInt32Array()
var nested := {"password": "swordfish", "home": Vector2(1, 2), "self": self, "list": [1, [2, [3, [4]]]]}

var _ticks := 0


func _ready() -> void:
	print("process ", OS.get_process_id(), " arguments ", " ".join(OS.get_cmdline_user_args()))
	_plant_script_error([])
	scored.connect(_on_scored)
	many.resize(1_000_000)
	if "--crowd" in OS.get_cmdline_user_args():
		_add_crowd()


func _add_crowd() -> void:
	for index in CROWDS:
		var crowd := Node3D.new()
		crowd.name = "Crowd%d" % index
		for person in CROWD:
			var node := Node3D.new()
			node.name = "Person%d_%d" % [index, person]
			node.add_to_group("people")
			crowd.add_child(node)
		add_child(crowd)


func _on_scored(_points: int) -> void:
	pass


func _physics_process(_delta: float) -> void:
	_ticks += 1
	print("tick ", _ticks)
	if _ticks != TICKS_BEFORE_FAULT:
		return
	var arguments := OS.get_cmdline_user_args()
	if "--hang" in arguments:
		while true:
			OS.delay_msec(100)
	if "--crash" in arguments:
		OS.crash("planted crash")


func _plant_script_error(empty: Array) -> void:
	print(empty[3])
