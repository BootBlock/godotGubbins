## A small game for the part `input` of tools/pitwall_check.py: it counts what its keys, its mouse and its menus do. Some of
## it is in the way that a real game has it: a jump read in `_process`, a menu that pauses the game, a covered button.
## With --size after --, it sets the size of its window itself. With --stretch, its view is larger than its window. With --slow, its frames take 100 ms.
## With --own-windows, it does not draw its other windows inside its own one.
class_name InputGame
extends Control

const SLOW_MSEC := 100
const PEEK_FRAMES := 600

## Each gives the frame that it is read in, and takes most of the time that a call has in one frame.
var moment_a: int:
	get = _moment
var moment_b: int:
	get = _moment
var moment_c: int:
	get = _moment
var walked := 0
var walks := 0
var jumps := 0
var jumps_in_process := 0
var held_in_process := 0
var releases := 0
var clicks := 0
var hints := 0
var windows := 0
## Whether the game's window now draws the other ones inside, and for how many frames the button Peek has shown one.
var embeds := true
var peeked := 0
var right_steps := 0
var covered := 0
var resumes := 0
var dialog_clicks := 0
var inner_clicks := 0
var saves := 0
var rings := 0
var potion_at := ""
var coin_at := ""
var gem_at := ""
var pearl_at := ""
var asked: String:
	get:
		return InputSlot.asked
var drops := 0
var drag_ends := 0
var drag_begins := 0
var deep_clicks := 0
var motions := 0
var mouse_at := Vector2.ZERO
var touches := 0
var fires := 0
var fire_events := 0
var stick_steps := 0
var gas := 0.0
var pads := 0
var lifts := 0
var second_lifts := 0
var swiped := Vector2.ZERO
var second_swiped := Vector2.ZERO
var world_clicks := 0
var looked := Vector2.ZERO
var shift_clicks := 0
var is_anything_down := false
## What a caller holds that did not wait for the end.
var waiting: Variant
var went_on: Variant


func _enter_tree() -> void:
	if "--size" in OS.get_cmdline_user_args():
		get_window().size = Vector2i(800, 600)
	if "--own-windows" in OS.get_cmdline_user_args():
		get_window().gui_embed_subwindows = false
	if "--stretch" in OS.get_cmdline_user_args():
		get_window().content_scale_size = Vector2i(1920, 1080)
		get_window().content_scale_mode = Window.CONTENT_SCALE_MODE_CANVAS_ITEMS
	if "--exclusive" in OS.get_cmdline_user_args():
		(%Dialog as Window).transient = true
		(%Dialog as Window).exclusive = true
	for action: String in ["move_forward", "jump", "fire"]:
		InputMap.add_action(action)
	for code: Key in [KEY_W, KEY_UP]:
		var walk := InputEventKey.new()
		walk.physical_keycode = code
		InputMap.action_add_event("move_forward", walk)
	var push := InputEventJoypadMotion.new()
	push.axis = JOY_AXIS_LEFT_Y
	push.axis_value = -1.0
	InputMap.action_add_event("move_forward", push)
	var fire := InputEventJoypadButton.new()
	fire.button_index = JOY_BUTTON_X
	InputMap.action_add_event("fire", fire)


func _ready() -> void:
	(%Start as Button).pressed.connect(func() -> void: clicks += 1)
	(%Peek as Button).mouse_entered.connect(_peek)
	(%Hint as Button).pressed.connect(func() -> void: hints += 1)
	(%Covered as Button).pressed.connect(func() -> void: covered += 1)
	(%Resume as Button).pressed.connect(_resume)
	(%Open as Button).pressed.connect(func() -> void: (%Dialog as Window).show())
	(%Inside as Button).pressed.connect(func() -> void: dialog_clicks += 1)
	(%Inner as Button).pressed.connect(func() -> void: inner_clicks += 1)
	(%Quit as Button).pressed.connect(func() -> void: get_tree().quit(3))
	(%Fleeting as Button).mouse_entered.connect(func() -> void: remove_child(%Fleeting as Button))
	# It takes a click only at its edge.
	var mask := BitMap.new()
	mask.create(Vector2i(64, 64))
	mask.set_bit_rect(Rect2i(0, 0, 64, 64), true)
	mask.set_bit_rect(Rect2i(16, 16, 32, 32), false)
	($Ring as TextureButton).texture_click_mask = mask
	($Ring as TextureButton).pressed.connect(func() -> void: rings += 1)
	($Chatty as Button).pressed.connect(func() -> void:
		for line in range(1, 101):
			print("chatter ", line))
	(%Hang as Button).pressed.connect(_hang)
	($Twins/Second/Deep as Button).pressed.connect(func() -> void: deep_clicks += 1)
	waiting = call(&"_wait_for_dialog")
	went_on = call(&"_wait_for_frame")


func _wait_for_dialog() -> void:
	await (%Dialog as Window).tree_exited


func _wait_for_frame() -> void:
	await get_tree().process_frame


func _process(_delta: float) -> void:
	potion_at = ""
	coin_at = ""
	gem_at = ""
	pearl_at = ""
	drops = 0
	for slot: InputSlot in [$Bag, $Belt, $Screen/View/Pocket, $Screen/View/Purse, $Crate, $Shelf, $Shelf/Case/View/Jar, $Shelf/Case/View/Bowl]:
		drops += slot.drops
		if slot.item == "potion":
			potion_at = slot.name
		elif slot.item == "coin":
			coin_at = slot.name
		elif slot.item == "gem":
			gem_at = slot.name
		elif slot.item == "pearl":
			pearl_at = slot.name
	embeds = get_window().gui_embed_subwindows
	peeked += int(peeked > 0)
	if peeked > PEEK_FRAMES:
		peeked = 0
		(%Dialog as Window).hide()
	windows = 0
	for id: int in DisplayServer.get_window_list():
		windows += int(id >= 0)
	jumps_in_process += int(Input.is_action_just_pressed("jump"))
	held_in_process += int(Input.is_action_pressed("jump"))
	releases += int(Input.is_action_just_released("jump"))
	if "--slow" in OS.get_cmdline_user_args():
		OS.delay_msec(SLOW_MSEC)


func _physics_process(_delta: float) -> void:
	walked += int(Input.is_action_pressed("move_forward"))
	walks += int(Input.is_action_just_pressed("move_forward"))
	jumps += int(Input.is_action_just_pressed("jump"))
	right_steps += int(Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT))
	fires += int(Input.is_action_just_pressed("fire"))
	stick_steps += int(Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down").y < -0.9)
	gas = maxf(gas, Input.get_joy_axis(0, JOY_AXIS_TRIGGER_RIGHT))
	pads = Input.get_connected_joypads().size()
	is_anything_down = Input.is_anything_pressed() or absf(Input.get_joy_axis(0, JOY_AXIS_LEFT_Y)) > 0.0


func _moment() -> int:
	OS.delay_usec(700)
	return Engine.get_process_frames()


func _notification(what: int) -> void:
	drag_ends += int(what == NOTIFICATION_DRAG_END)
	drag_begins += int(what == NOTIFICATION_DRAG_BEGIN)


func _input(event: InputEvent) -> void:
	var motion := event as InputEventMouseMotion
	if motion != null:
		looked += motion.relative
		motions += 1
		mouse_at = motion.position
	fire_events += int(event is InputEventJoypadButton and event.is_pressed())
	var touch := event as InputEventScreenTouch
	if touch != null:
		touches += int(touch.pressed)
		lifts += int(not touch.pressed and touch.index == 0)
		second_lifts += int(not touch.pressed and touch.index == 1)
	var swipe := event as InputEventScreenDrag
	if swipe != null and swipe.index == 0:
		swiped += swipe.relative
	elif swipe != null:
		second_swiped += swipe.relative
	var button := event as InputEventMouseButton
	if button != null and button.pressed and button.shift_pressed:
		shift_clicks += 1


func _unhandled_input(event: InputEvent) -> void:
	var key := event as InputEventKey
	if key != null and key.pressed and key.keycode == KEY_S and key.ctrl_pressed:
		saves += 1
	if event.is_action_pressed("ui_cancel"):
		(%Menu as Control).show()
		get_tree().paused = true
	var button := event as InputEventMouseButton
	if button != null and button.pressed:
		world_clicks += 1


func _resume() -> void:
	resumes += 1
	(%Menu as Control).hide()
	get_tree().paused = false


func _peek() -> void:
	peeked = 1
	(%Dialog as Window).show()


func _hang() -> void:
	while true:
		OS.delay_msec(100)
