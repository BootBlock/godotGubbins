## A small game for tools/pitwall_check.py, which starts it through the pitwall program. It says who it is, plants an
## error, counts its physics frames, and hangs or crashes where its arguments ask for that.
## Arguments after --: --hang, --crash, --crowd for 10,000 nodes more, and --colours for a window in four colours, with
## --hdr, --low-processor and --still, where the engine draws no frame by itself from STILL_FROM to STILL_TO.
class_name PitwallGame
extends Node

signal scored(points: int)

## A node that ends as soon as its property is read. New arrays take its memory at once, so a later use of it crashes.
class Fleeting:
	extends Node

	const LAST := &"last_words"
	const MOST_BYTES := 1600

	static var _in_its_place: Array[PackedByteArray] = []

	func _get_property_list() -> Array[Dictionary]:
		return [{"name": LAST, "type": TYPE_STRING, "usage": PROPERTY_USAGE_DEFAULT}]

	func _get(property: StringName) -> Variant:
		if property != LAST:
			return null
		free()
		for size in range(16, MOST_BYTES, 16):
			for _copy in 64:
				var bytes := PackedByteArray()
				bytes.resize(size)
				bytes.fill(255)
				_in_its_place.append(bytes)
		return "gone"


const TICKS_BEFORE_FAULT := 120

const CROWDS := 100
const CROWD := 99

const COLOUR_TICKS := 20
const STILL_FROM := 10
const STILL_TO := 300
const FIRST_COLOURS: Array[Color] = [Color8(255, 0, 0), Color8(255, 255, 0)]
const OTHER_COLOURS: Array[Color] = [Color8(0, 200, 40), Color8(10, 30, 240), Color8(128, 128, 128)]

var api_key := "swordfish"
var privateKey := "swordfish"
var long_text := "x".repeat(1000)
var many := PackedInt32Array()
var nested := {"password": "swordfish", "home": Vector2(1, 2), "self": self, "list": [1, [2, [3, [4]]]]}

var _ticks := 0
var _first_colour: ColorRect


func _ready() -> void:
	print("process ", OS.get_process_id(), " arguments ", " ".join(OS.get_cmdline_user_args()))
	_plant_script_error([])
	scored.connect(_on_scored)
	many.resize(1_000_000)
	var entry := LineEdit.new()
	entry.name = "Entry"
	entry.visible = false
	entry.secret = true
	entry.text = "swordfish"
	add_child(entry)
	var fleeting := Fleeting.new()
	fleeting.name = "Fleeting"
	add_child(fleeting)
	if "--crowd" in OS.get_cmdline_user_args():
		_add_crowd()
	if "--colours" in OS.get_cmdline_user_args():
		_show_colours()


func _show_colours() -> void:
	get_viewport().use_hdr_2d = "--hdr" in OS.get_cmdline_user_args()
	OS.low_processor_usage_mode = "--low-processor" in OS.get_cmdline_user_args()
	for index in 4:
		var part := ColorRect.new()
		part.anchor_left = index % 2 * 0.5
		part.anchor_right = part.anchor_left + 0.5
		part.anchor_top = floorf(index / 2.0) * 0.5
		part.anchor_bottom = part.anchor_top + 0.5
		part.color = FIRST_COLOURS[0] if index == 0 else OTHER_COLOURS[index - 1]
		add_child(part)
		if index == 0:
			_first_colour = part
	print("window mode %d, no focus %s, audio %s, can draw %s, by %s with %s" % [DisplayServer.window_get_mode(),
			DisplayServer.window_get_flag(DisplayServer.WINDOW_FLAG_NO_FOCUS), AudioServer.get_driver_name(), DisplayServer.window_can_draw(), RenderingServer.get_video_adapter_name(),
			RenderingServer.get_current_rendering_method()])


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
	if _first_colour != null:
		if _ticks in [STILL_FROM, STILL_TO] and "--still" in OS.get_cmdline_user_args():
			RenderingServer.render_loop_enabled = _ticks == STILL_TO
		_first_colour.color = FIRST_COLOURS[floori(float(_ticks) / COLOUR_TICKS) % 2]
	print("tick ", _ticks, " drawn ", Engine.get_frames_drawn())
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
