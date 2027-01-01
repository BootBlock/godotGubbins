## A game for the drawn checks of Pitwall's tool `experiment`. It stands still, and its whole picture has one colour, `back`.
## After each drawn frame it reads what its windows show, and keeps each frame that differs from the one before it.
##
## --second-window: shows another window too, which has the colour as well.
## --hdr: draws its windows with HDR 2D.
## --high-contrast: gives the suite its palette of high contrast.
## --load: has a shader over the whole window whose work is `loops`, and no longer reads its windows, which would take time.
## --count-frames: draws each frame itself, also while it is paused, and its colour is the number of the frame (`counted`) instead of `back`. It does not read its windows.
## --hdr-on-key: turns HDR 2D on at the first key, also while it is paused. The engine then makes the picture of the window anew.
## --busy: keeps the graphics card busy with that shader all the time, also while its window is minimised.
extends Control

const OWN_COLOUR := Color8(32, 64, 160)
## The parts of a window, from its edges on, that are looked at. Above them is the text of the cover.
const COLUMNS: Array[float] = [0.02, 0.5, 0.98]
const ROWS: Array[float] = [0.35, 0.6, 0.98]
const MOST_KEPT := 8
## The values that one part of the colour holds of `counted`, and the step between them. tools/pitwall_check.py reads them.
const COUNTS_IN_A_PART := 64
const COUNT_STEP := 4
## Rounding alone moves a value by one, and the cover rounds a second time.
const MOST_FAULT := 2
const BUSY_LOOPS := 20000
const BUSY_SIZE := Vector2i(1920, 1080)
const LOAD := "shader_type canvas_item;
uniform int loops = 0;
void fragment() {
	float sum = UV.x;
	for (int i = 0; i < loops; i++) {
		sum = fract(sin(sum * 12.9898 + float(i)) * 43758.5453);
	}
	COLOR = vec4(sum * 0.01, 0.2, 0.3, 1.0);
}"

var back := OWN_COLOUR:
	set(value):
		if value != back:
			changes += 1
		back = value
		for sheet: ColorRect in _sheets:
			sheet.color = value
## How often `back` changed.
var changes := 0
## How many frames were read, and the first of those that showed something else than the one before.
var frames_read := 0
var flickers := PackedStringArray()

## The number of the last frame that was drawn, and what it was as a key came.
var counted := 0
var counted_at_key := -1

var _sheets: Array[ColorRect] = []
var _windows: Array[Window] = []
var _turns_hdr_on := false
var _shown: Array[PackedByteArray] = []


func _ready() -> void:
	var arguments := OS.get_cmdline_user_args()
	if arguments.has("--high-contrast"):
		GubbinsHost.get_installed().colour_scheme = GubbinsHost.SCHEME_HIGH_CONTRAST
	_turns_hdr_on = arguments.has("--hdr-on-key")
	set_process_input(_turns_hdr_on or arguments.has("--count-frames"))
	process_mode = Node.PROCESS_MODE_ALWAYS if is_processing_input() else Node.PROCESS_MODE_INHERIT
	_windows.append(get_window())
	_sheets.append(%Back as ColorRect)
	if arguments.has("--second-window"):
		var second := Window.new()
		second.size = Vector2i(320, 240)
		second.unfocusable = true
		var sheet := ColorRect.new()
		sheet.set_anchors_preset(Control.PRESET_FULL_RECT)
		second.add_child(sheet)
		get_tree().root.gui_embed_subwindows = false
		add_child(second)
		_windows.append(second)
		_sheets.append(sheet)
	for window: Window in _windows:
		window.use_hdr_2d = arguments.has("--hdr")
		_shown.append(PackedByteArray())
	back = OWN_COLOUR
	for sheet: ColorRect in _sheets:
		sheet.color = OWN_COLOUR
	if arguments.has("--load"):
		_sheets[0].material = _load(0)
	elif arguments.has("--busy"):
		_keep_busy()
	elif arguments.has("--count-frames"):
		get_tree().process_frame.connect(_count_frame)
	else:
		RenderingServer.frame_post_draw.connect(_read_windows)


func _input(event: InputEvent) -> void:
	if event is InputEventKey and event.is_pressed():
		counted_at_key = counted
		if _turns_hdr_on:
			get_window().use_hdr_2d = true


func _load(loops: int) -> ShaderMaterial:
	var shader := Shader.new()
	shader.code = LOAD
	var material := ShaderMaterial.new()
	material.shader = shader
	material.set_shader_parameter(&"loops", loops)
	return material


func _keep_busy() -> void:
	var view := SubViewport.new()
	view.size = BUSY_SIZE
	view.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	var sheet := ColorRect.new()
	sheet.size = BUSY_SIZE
	sheet.material = _load(BUSY_LOOPS)
	view.add_child(sheet)
	add_child(view)
	# The engine draws nothing for a minimised window.
	get_tree().process_frame.connect(func() -> void: RenderingServer.force_draw(false))


## The engine draws nothing for a minimised window. The step is wide, so rounding changes no number.
func _count_frame() -> void:
	counted += 1
	# A node would be drawn anew only after this, and so show its number one frame late.
	var sheet := _sheets[0].get_canvas_item()
	RenderingServer.canvas_item_clear(sheet)
	var low := counted % COUNTS_IN_A_PART
	var high := counted / COUNTS_IN_A_PART % COUNTS_IN_A_PART
	RenderingServer.canvas_item_add_rect(sheet, Rect2(Vector2.ZERO, _sheets[0].size), Color8(low * COUNT_STEP, high * COUNT_STEP, OWN_COLOUR.b8))
	RenderingServer.force_draw(false)


func _read_windows() -> void:
	frames_read += 1
	for index: int in _windows.size():
		var window := _windows[index]
		var image := window.get_texture().get_image()
		if image == null or image.is_empty():
			continue
		if window.use_hdr_2d:
			image.linear_to_srgb()
		var seen := PackedByteArray()
		for row: float in ROWS:
			for column: float in COLUMNS:
				var colour := image.get_pixel(int(column * image.get_width()), int(row * image.get_height()))
				seen.append_array([colour.r8, colour.g8, colour.b8])
		if not _shown[index].is_empty() and _differs(seen, _shown[index]) and flickers.size() < MOST_KEPT:
			flickers.append("window %d, frame %d, after %d changes: %s" % [index, Engine.get_process_frames(), changes, seen.slice(0, 3)])
		_shown[index] = seen


func _differs(one: PackedByteArray, other: PackedByteArray) -> bool:
	for place: int in one.size():
		if absi(one[place] - other[place]) > MOST_FAULT:
			return true
	return false
