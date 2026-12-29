## A small game that prints nothing after its start, for the part `silent` of tools/pitwall_check.py. Arguments after --:
## --loop for a loop that calls a function which waits for the next frame, --waits for functions that wait in every way that the check names, --many for more waits than an answer names, --crowd
## for 10,000 nodes more, --windows for a message window, a second window, a menu and a tooltip, --slow for five frames a second,
## --very-slow for a frame that takes longer than a second, and --alert for a message window of the system.
extends Node

signal door_opened

const MOST_FRAMES := 30
const LONG_S := 600.0
const MANY := 25
const CROWD := 10_000
const SLOW_MS := 200
const VERY_SLOW_MS := 1_400
const TICKS_BEFORE_ALERT := 60

class Waiter:
	extends Node

	func wait_for(what: Signal) -> void:
		await what


var _frame_ms := 0
var _ticks := 0


func _ready() -> void:
	Engine.max_fps = MOST_FRAMES
	var arguments := OS.get_cmdline_user_args()
	if "--waits" in arguments:
		_wait_in_every_way()
	if "--loop" in arguments:
		_wait_in_a_loop()
	if "--many" in arguments:
		for index in MANY:
			_wait_for(_new_timer("Bell%d" % index).timeout)
	if "--crowd" in arguments:
		_add_crowd()
	if "--windows" in arguments:
		_open_windows()
	if "--slow" in arguments:
		_frame_ms = SLOW_MS
	if "--very-slow" in arguments:
		_frame_ms = VERY_SLOW_MS
	print("process ", OS.get_process_id(), " is silent from now on")


func _process(_delta: float) -> void:
	OS.delay_msec(_frame_ms)


func _physics_process(_delta: float) -> void:
	_ticks += 1
	if _ticks == TICKS_BEFORE_ALERT and "--alert" in OS.get_cmdline_user_args():
		OS.alert("The disk is full.", "Save failed")


func _wait_in_every_way() -> void:
	# No wait: a connection for one time.
	door_opened.connect(func() -> void: pass, CONNECT_ONE_SHOT)
	_wait_for(door_opened)
	_print_what_a_wait_tells()
	_wait_for(_new_timer("Running").timeout)
	var stopped := _new_timer("Stopped")
	_wait_for(stopped.timeout)
	stopped.stop()
	var held := _new_timer("Held")
	_wait_for(held.timeout)
	held.paused = true
	var tween := create_tween()
	tween.tween_interval(LONG_S)
	_wait_for(tween.finished)
	_wait_for(get_tree().node_configuration_warning_changed)
	_wait_for(door_opened)
	_wait_for_each(get_tree().process_frame)
	_wait_for_each(get_tree().physics_frame)
	# The engine tells nothing of these two.
	_wait_for(get_tree().create_timer(LONG_S).timeout)
	_wait_for(Resource.new().changed)
	# A wait ends with the node that has the signal, and with the node that waits.
	var gone := Node.new()
	add_child(gone)
	_wait_for(gone.renamed)
	gone.free()
	var waiter := Waiter.new()
	add_child(waiter)
	waiter.wait_for(door_opened)
	waiter.free()


## Without an end, as a loop that waits for something that never comes.
func _wait_in_a_loop() -> void:
	while is_inside_tree():
		await SilentFrames.next(get_tree())


func _wait_for(what: Signal) -> void:
	await what


## Prints all that the engine shows of a function that waits, beyond what every RefCounted has.
func _print_what_a_wait_tells() -> void:
	var waiting: Object = (door_opened.get_connections().back().callable as Callable).get_object()
	var plain := RefCounted.new()
	var told: Array[String] = []
	for list: StringName in [&"get_method_list", &"get_property_list", &"get_signal_list"]:
		var known: Array = (plain.call(list) as Array).map(_name_of)
		for item: Dictionary in waiting.call(list):
			if item.name not in known:
				told.append(item.name)
	print("a wait tells ", ", ".join(told))


func _name_of(item: Dictionary) -> String:
	return item.name


## Waits again as soon as the signal comes, as a loop that looks at something in each frame.
func _wait_for_each(what: Signal) -> void:
	while true:
		await what


func _new_timer(timer_name: String) -> Timer:
	var timer := Timer.new()
	timer.name = timer_name
	timer.wait_time = LONG_S
	timer.autostart = true
	add_child(timer)
	return timer


func _add_crowd() -> void:
	for index in CROWD:
		var node: Node
		match index % 4:
			0: node = Node3D.new()
			1: node = Label.new()
			2: node = Sprite2D.new()
			_: node = Timer.new()
		add_child(node)


func _open_windows() -> void:
	var dialog := AcceptDialog.new()
	dialog.name = "SaveFailed"
	dialog.title = "Save failed"
	dialog.dialog_text = "The disk\nis full."
	var tools := Window.new()
	tools.name = "Tools"
	tools.title = "Tools"
	tools.size = Vector2i(80, 60)
	add_child(tools)
	var menu := PopupMenu.new()
	menu.add_item("Copy")
	add_child(menu)
	menu.popup()
	# As the engine makes the window of a tooltip.
	var tooltip := PopupPanel.new()
	tooltip.set_flag(Window.FLAG_NO_FOCUS, true)
	tooltip.set_flag(Window.FLAG_POPUP, false)
	tooltip.set_flag(Window.FLAG_MOUSE_PASSTHROUGH, true)
	add_child(tooltip)
	tooltip.show()
	var hidden := Window.new()
	hidden.title = "Hidden"
	hidden.visible = false
	add_child(hidden)
	add_child(dialog)
	dialog.popup_centered()
