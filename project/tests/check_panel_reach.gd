## Everything of the panel can be reached, by the pointer and by the keyboard alone. The regressions each check catches: a
## tab taller than the panel with nothing that says so, or a bar that no pointer can drag; a bar over a tab that fits; rows
## that the keyboard skips, does not scroll to or cannot pin; a tab that no key opens; a cut text whose full form only a
## pointer gets; a focus that the panel never lets go; and a panel that holds the focus and writes or draws while nothing
## that it shows changes; a key after a click that moves a place nobody sees; and Enter on a row that is out of view.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const KEY := &"reach"
const TALL_ROWS := 40
const FEW_ROWS := 2
const PANEL := Vector2(300, 400)
const LONG_LABEL := "A label of the game that is far too long for the width of this panel, %d"
## The right edge of the panel is this far from the middle of its scroll bar: half the padding of the shipped frame.
const BAR_INSET := 8.0
## More presses than the panel has stops.
const MOST_PRESSES := TALL_ROWS + 10
const STILL_FRAMES := 60


## Rows that hold still, with labels too long for the panel.
class LongRows extends GubbinsSource:
	func _get_rows() -> Array[GubbinsRowSpec]:
		var rows: Array[GubbinsRowSpec] = []
		for index in TALL_ROWS:
			var row := GubbinsRowSpec.new()
			row.id = StringName("row_%d" % index)
			row.label_key = StringName(LONG_LABEL % index)
			row.unit = GubbinsRowSpec.UNIT_COUNT
			rows.append(row)
		return rows

	func _sample(_now_usec: int) -> PackedFloat64Array:
		var values := PackedFloat64Array()
		values.resize(TALL_ROWS)
		return values


func run(checks: Checks, tree: SceneTree) -> void:
	# Without Redline a panel has no rows to reach. check_redline proves that state.
	if not GubbinsModules.is_enabled("redline"):
		return
	var source := LongRows.new()
	GubbinsFigures.register_source(KEY, source)
	for step: Callable in [_check_scroll_bar, _check_keyboard, _check_keyboard_after_click, _check_keyboard_out_of_view, _check_rest]:
		if checks.is_mine():
			await step.call(checks, tree)
	GubbinsFigures.unregister_source(KEY)


## A panel with a tab of `TALL_ROWS` rows and one of `FEW_ROWS`, with pins of its own, in the tree.
func _show_panel(tree: SceneTree) -> GubbinsPanelView:
	var tabs: Array[GubbinsLayoutTab] = []
	for count: int in [TALL_ROWS, FEW_ROWS]:
		var tab := GubbinsLayoutTab.new()
		tab.title_key = StringName("%d rows" % count)
		var items := PackedStringArray()
		for index in count:
			items.append("%s/row_%d" % [KEY, index])
		tab.items = items
		tabs.append(tab)
	var layout := GubbinsLayout.new()
	layout.tabs = tabs
	var panel := GubbinsPanelView.new()
	panel.layout = layout
	panel.pins = GubbinsPins.new()
	panel.size = PANEL
	tree.root.add_child(panel)
	return panel


static func _press(panel: Control, action: StringName) -> void:
	for pressed: bool in [true, false]:
		var key := InputEventAction.new()
		key.action = action
		key.pressed = pressed
		panel.get_viewport().push_input(key)


static func _mouse(panel: Control, at: Vector2, pressed: bool) -> void:
	var button := InputEventMouseButton.new()
	button.button_index = MOUSE_BUTTON_LEFT
	button.pressed = pressed
	button.position = at
	button.global_position = at
	panel.get_viewport().push_input(button)


## The first row that the panel shows, as its tooltip tells it: each label of these rows is cut, so the tooltip starts with it.
static func _first_shown(panel: GubbinsPanelView) -> String:
	for y in int(panel.size.y):
		var told := panel.get_tooltip(Vector2(panel.size.x * 0.5, y))
		if not told.is_empty():
			return told.get_slice("\n", 0)
	return ""


func _check_scroll_bar(checks: Checks, tree: SceneTree) -> void:
	var panel := _show_panel(tree)
	await Checks.frames(tree, 2)
	var bar := Vector2(panel.size.x - BAR_INSET, 0.0)
	checks.expect_eq(_first_shown(panel), LONG_LABEL % 0, "a tab starts at its first row, and its tooltip tells a cut label whole")
	_mouse(panel, bar + Vector2(0.0, panel.size.y * 0.5), true)
	var middle := _first_shown(panel)
	checks.expect(middle != LONG_LABEL % 0, "a press on the bar of a tall tab scrolls it")
	var drag := InputEventMouseMotion.new()
	drag.button_mask = MOUSE_BUTTON_MASK_LEFT
	drag.position = bar
	drag.global_position = bar
	panel.get_viewport().push_input(drag)
	checks.expect_eq(_first_shown(panel), LONG_LABEL % 0, "a pointer drags the bar back to the top, from %s" % middle)
	_mouse(panel, bar, false)
	panel.current_tab = 1
	await Checks.frames(tree, 2)
	_mouse(panel, bar + Vector2(0.0, panel.size.y * 0.25), true)
	_mouse(panel, bar + Vector2(0.0, panel.size.y * 0.25), false)
	checks.expect_eq(_first_shown(panel), LONG_LABEL % 0, "a tab that fits does not scroll")
	panel.free()


func _check_keyboard(checks: Checks, tree: SceneTree) -> void:
	var panel := _show_panel(tree)
	await Checks.frames(tree, 2)
	panel.grab_focus()
	var heard := PackedStringArray()
	for press in MOST_PRESSES:
		_press(panel, &"ui_down")
		var name := panel.accessibility_name
		if heard.is_empty() or heard[-1] != name:
			heard.append(name)
	var wanted := PackedStringArray()
	for index in TALL_ROWS:
		wanted.append(LONG_LABEL % index)
	checks.expect_eq(heard.slice(0, TALL_ROWS), wanted, "the keyboard stops at each row in order")
	checks.expect_eq(heard.size(), TALL_ROWS + 1, "and then at the footer")
	checks.expect(panel.accessibility_description.contains("does not include the time of a click"),
			"which tells what the costs in it leave out")
	_press(panel, &"ui_up")
	var last := LONG_LABEL % (TALL_ROWS - 1)
	checks.expect(panel.accessibility_description.contains(last), "the keyboard gets the full form of a cut label")
	checks.expect(_shows(panel, last), "the panel scrolls to the row that the keyboard is on")
	_press(panel, &"ui_accept")
	checks.expect_eq(panel.pins.ids, PackedStringArray(["%s/row_%d" % [KEY, TALL_ROWS - 1]]), "Enter pins that row")
	_press(panel, &"ui_right")
	checks.expect_eq(panel.current_tab, 1, "the right arrow opens the next tab")
	_press(panel, &"ui_left")
	checks.expect_eq(panel.current_tab, 0, "the left arrow opens the one before it")
	_press(panel, &"ui_cancel")
	checks.expect(not panel.has_focus(), "Escape lets the focus go")
	panel.free()


## A click gives a focus that the engine does not show. The first key must show it.
func _check_keyboard_after_click(checks: Checks, tree: SceneTree) -> void:
	# Without a window the engine never sees the pointer over the root, and then a click gives no focus.
	var screen := SubViewport.new()
	screen.size = PANEL
	tree.root.add_child(screen)
	var panel := _show_panel(tree)
	panel.reparent(screen)
	await Checks.frames(tree, 2)
	var middle := panel.size * 0.5
	_mouse(panel, middle, true)
	_mouse(panel, middle, false)
	checks.expect(panel.has_focus() and not panel.has_focus(true), "a click gives the panel a focus that does not show")
	_press(panel, &"ui_down")
	checks.expect(panel.has_focus(true), "the first key after a click shows the focus")
	checks.expect_eq(panel.accessibility_name, LONG_LABEL % 0, "and that key goes to the first row")
	checks.expect(panel.accessibility_description.begins_with("0"), "a screen reader gets the value of the row first (%s)" %
			panel.accessibility_description.get_slice("\n", 0))
	screen.free()


## Enter acts only on a row that shows, and a layout with fewer rows leaves the keyboard on no row that is gone.
func _check_keyboard_out_of_view(checks: Checks, tree: SceneTree) -> void:
	var panel := _show_panel(tree)
	await Checks.frames(tree, 2)
	panel.grab_focus()
	_press(panel, &"ui_down")
	# Two pages, because a page ends in a row that it shows in part, and the next one starts with it.
	_press(panel, &"ui_page_down")
	_press(panel, &"ui_page_down")
	checks.expect_eq(panel.accessibility_name, _first_shown(panel), "a page takes the keyboard to its first row")
	for notch in TALL_ROWS:
		var wheel := InputEventMouseButton.new()
		wheel.button_index = MOUSE_BUTTON_WHEEL_UP
		wheel.pressed = true
		wheel.position = panel.size * 0.5
		wheel.global_position = wheel.position
		panel.get_viewport().push_input(wheel)
	var away := panel.accessibility_name
	_press(panel, &"ui_accept")
	checks.expect(panel.pins.ids.is_empty(), "Enter pins no row that is out of view")
	checks.expect(_shows(panel, away), "it shows that row first")
	_press(panel, &"ui_accept")
	checks.expect_eq(panel.pins.ids.size(), 1, "and pins it then")
	var short := GubbinsLayout.new()
	short.tabs = [panel.layout.tabs[1]]
	panel.layout = short
	await Checks.frames(tree, 2)
	_press(panel, &"ui_down")
	checks.expect_eq(panel.accessibility_name, LONG_LABEL % 0, "a new layout starts the keyboard at its first row")
	panel.free()


## Whether a row of the panel in view has the label `label`.
static func _shows(panel: GubbinsPanelView, label: String) -> bool:
	for y in int(panel.size.y):
		if panel.get_tooltip(Vector2(panel.size.x * 0.5, y)).begins_with(label):
			return true
	return false


func _check_rest(checks: Checks, tree: SceneTree) -> void:
	var panel := _show_panel(tree)
	panel.grab_focus()
	_press(panel, &"ui_down")
	await tree.create_timer(1.0).timeout
	var texts := panel.get_text_writes()
	var draws := [0]
	panel.draw.connect(func() -> void: draws[0] += 1)
	await Checks.frames(tree, STILL_FRAMES)
	# The footer tells the cost of the panel itself, which changes: two values, at most once a second.
	var seconds := ceili(STILL_FRAMES / maxf(1.0, Engine.get_frames_per_second())) + 1
	checks.expect(panel.get_text_writes() - texts <= seconds * 2, "a panel with the focus writes nothing but its footer (%d texts)" %
			(panel.get_text_writes() - texts))
	checks.expect_eq(draws[0], 0, "a panel with the focus is not drawn again while nothing changes")
	panel.free()
