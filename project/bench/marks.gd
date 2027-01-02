## Draws the graph of the parts of the frame with marked frames, and judges at each mark that a person sees what was long.
## tools/graph_marks_check.py runs it, on a desktop that no screen shows.
##
## Run: godot --path project --script res://bench/marks.gd -- --out=<folder>
##
## The cases, each with a picture of its name: wait is a long frame whose time is in none of the parts, draw one whose
## time is in the drawing, newest a long wait in the newest frame, pause one wait
## of two seconds among short frames, and two a long wait and one of two seconds. calm has no long frame.
extends SceneTree

const ScriptedFrames := preload("res://bench/look.gd").ScriptedFrames
const GROUND := Color(0.25, 0.3, 0.35)
const PANEL := Rect2i(16, 16, 640, 400)
## More frames than the graph holds, so that no mark of an earlier case stays.
const CALM_FRAMES := 700
## The frames from a long frame to the next long one or to the newest.
const FRAMES_AFTER := 200
## The newest frame ends where the next one begins.
const NEXT_FRAME := 1
## The times of a short frame, in microseconds.
const PHYSICS := 400
const PROCESS := 5_000
const DRAW := 3_000
const WHOLE := 16_667
const LONG := 60_000
const PAUSE := 2_000_000
## The frames a graph is given to show its last samples.
const SETTLE_FRAMES := 40
## How much redder than green and blue the column of a mark is. No part and no other line of the graph is so red.
const MARK_REDNESS := 0.35
## The same of the part of the drawing, which is pink.
const DRAW_REDNESS := 0.1
## The height of a column that a person sees, and the most that the pointer of a mark has, in pixels.
const COLUMN_LEAST := 45
const POINTER_MOST := 10
## A part of the graph that no mark is in.
const BESIDE_MARKS := Rect2i(60, 110, 60, 125)

var _frames: ScriptedFrames
var _out := ""
var _failed := false


func _initialize() -> void:
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--out="):
			_out = argument.trim_prefix("--out=")
	if _out.is_empty():
		printerr("marks: Give --out.")
		quit(1)
		return
	_draw_cases()


func _draw_cases() -> void:
	await process_frame
	Engine.max_fps = 60
	root.size = PANEL.size + PANEL.position * 2
	RenderingServer.set_default_clear_color(GROUND)
	GubbinsHost.get_installed().motion = GubbinsHost.MOTION_REDUCED
	var tab := GubbinsLayoutTab.new()
	tab.title_key = &"Frames"
	tab.items = PackedStringArray(["graph.parts"])
	var layout := GubbinsLayout.new()
	layout.tabs = [tab] as Array[GubbinsLayoutTab]
	var panel := GubbinsPanelView.new()
	panel.layout = layout
	panel.position = PANEL.position
	panel.size = PANEL.size
	root.add_child(panel)
	for frame in 2:
		await process_frame
	_frames = ScriptedFrames.new(false)
	var calm := await _draw_case("calm", [])
	var wait := await _draw_case("wait", [Vector2i(DRAW, LONG)])
	_expect_wait(wait, calm, "a long wait")
	_expect_told(panel, wait, "60.0", "51.6")
	var long_draw := await _draw_case("draw", [Vector2i(LONG - PHYSICS - PROCESS, LONG)])
	_expect(_highest(long_draw, MARK_REDNESS).y <= POINTER_MOST, "a long draw has no column of its mark, because a part has its time")
	_expect(_highest(long_draw, DRAW_REDNESS).y >= COLUMN_LEAST, "a long draw has a column of its part")
	var newest := await _draw_case("newest", [Vector2i(DRAW, LONG)], NEXT_FRAME)
	_expect_wait(newest, calm, "a long wait in the newest frame")
	_expect_told(panel, newest, "60.0", "51.6")
	var pause := await _draw_case("pause", [Vector2i(DRAW, PAUSE)])
	_expect_wait(pause, calm, "a wait of two seconds")
	_expect_told(panel, pause, "2.0 s", "2.0 s")
	_expect_wait(await _draw_case("two", [Vector2i(DRAW, LONG), Vector2i(DRAW, PAUSE)]), calm, "a long wait and one of two seconds")
	_frames.end()
	quit(1 if _failed else 0)


## The mark of a wait is a column, and the parts of the short frames stay as high as in `calm`, where no frame is long.
func _expect_wait(picture: Image, calm: Image, what: String) -> void:
	_expect(_highest(picture, MARK_REDNESS).y >= COLUMN_LEAST, what + " has a column of its mark")
	_expect(picture.get_region(BESIDE_MARKS).get_data() == calm.get_region(BESIDE_MARKS).get_data(), what + " leaves the parts readable")


## The tooltip at the column of the mark tells how long the frame was, and how much of it is in none of the parts.
func _expect_told(panel: Control, picture: Image, whole: String, rest: String) -> void:
	var column := Vector2(_highest(picture, MARK_REDNESS).x, BESIDE_MARKS.get_center().y)
	var told := panel.get_tooltip(column - panel.position)
	_expect(told.begins_with("Hitch: " + whole) and told.contains("In none of its parts: " + rest), "the tooltip at the mark tells the frame (%s)" % told)


## Draws short frames with long ones among them, `after` frames from each to the next, and saves the picture, which it returns.
## Of each long frame it takes the time of the drawing and the whole time.
func _draw_case(case: String, long_frames: Array[Vector2i], after := FRAMES_AFTER) -> Image:
	_short_frames(CALM_FRAMES)
	for long in long_frames:
		_frames.mark(PHYSICS, PROCESS, long.x, long.y)
		_short_frames(after)
	for frame in SETTLE_FRAMES:
		await process_frame
	await RenderingServer.frame_post_draw
	var picture := root.get_texture().get_image()
	var error := picture.save_png(_out.path_join(case + ".png"))
	_expect(error == OK, "the picture %s is written (%s)" % [case, error_string(error)])
	return picture


func _expect(is_right: bool, what: String) -> void:
	print("ok: " if is_right else "FAIL: ", what)
	_failed = _failed or not is_right


## The highest column of pixels in `picture` that are redder than green and blue by `redness` or more: where it is, and its height.
static func _highest(picture: Image, redness: float) -> Vector2i:
	var highest := Vector2i.ZERO
	for x in picture.get_width():
		var run := 0
		for y in picture.get_height():
			var colour := picture.get_pixel(x, y)
			run = run + 1 if colour.r - maxf(colour.g, colour.b) >= redness else 0
			if run > highest.y:
				highest = Vector2i(x, run)
	return highest


func _short_frames(count: int) -> void:
	for frame in count:
		_frames.mark(PHYSICS, PROCESS, DRAW, WHOLE)
