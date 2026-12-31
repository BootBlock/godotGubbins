## The views of the suite have only their own theme. A loud theme (`loud_theme.gd`) is on the root window and on the
## parent of each view, and defines every item of every type. The regressions this catches: an item of a control in a
## view, of its menus, its dialog or its tooltip that `ui_default.tres` does not define, so that the game's reaches it; a
## theme that a game sets on a view and that stays; a board that reads the game's font, spacing or frame; an option that
## is gone and still changes the look; and a hook of a game's host that still draws the tooltips.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const LoudTheme := preload("res://tests/loud_theme.gd")

const GONE: PackedStringArray = ["palette", "ui_theme", "use_project_theme", "get_default_ui_theme", "show_tooltip",
		"hide_tooltip", "_colour", "_suite_theme", "_show_tooltip", "_hide_tooltip"]


## Keeps the warnings of the engine's log.
class Warnings extends Logger:
	var _lock := Mutex.new()
	var _said: PackedStringArray = []

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _notify: bool,
			type: int, _traces: Array[ScriptBacktrace]) -> void:
		if type == ERROR_TYPE_WARNING:
			_lock.lock()
			_said.append(code + rationale)
			_lock.unlock()

	## How many warnings name `option`.
	func count(option: String) -> int:
		_lock.lock()
		var found := 0
		for text in _said:
			found += int(text.contains(option + " does nothing now"))
		_lock.unlock()
		return found


## A host of a game that was written for an earlier build: each hook of the look that is gone.
class OldHost extends GubbinsHost:
	var calls: PackedStringArray = []

	func _colour(_role: StringName) -> Color:
		calls.append("_colour")
		return LoudTheme.COLOUR

	func _suite_theme() -> Theme:
		calls.append("_suite_theme")
		return Theme.new()

	func _show_tooltip(_text: String, _rect: Rect2) -> bool:
		calls.append("_show_tooltip")
		return true

	func _hide_tooltip() -> void:
		calls.append("_hide_tooltip")


func run(checks: Checks, tree: SceneTree) -> void:
	var previous := GubbinsHost.get_installed()
	var loud := LoudTheme.new()
	var old := OldHost.new()
	var warnings := Warnings.new()
	OS.add_logger(warnings)
	GubbinsHost.install(old)
	GubbinsHost.install(old)
	_check_gone(checks, old, loud)
	_check_gone(checks, old, loud)
	var root_theme := tree.root.theme
	tree.root.theme = loud.theme
	var game := PanelContainer.new()
	game.theme = loud.theme
	tree.root.add_child(game)
	for view in _views():
		game.add_child(view)
		await Checks.frames(tree, 2)
		await _check_view(checks, tree, view, loud)
		view.queue_free()
		await tree.process_frame
	checks.expect_eq(old.calls, PackedStringArray(), "no hook of the look that is gone is called")
	OS.remove_logger(warnings)
	for option in GONE:
		checks.expect_eq(warnings.count("GubbinsHost." + option), 1, "one warning says that %s is gone" % option)
	checks.expect(game.theme == loud.theme, "the control of the game keeps its theme")
	game.queue_free()
	tree.root.theme = root_theme
	GubbinsHost.install(previous)
	await tree.process_frame


static func _views() -> Array[Control]:
	var args := OS.get_cmdline_user_args()
	var views: Array[Control] = []
	if not args.has("--redline-off"):
		views.append_array([GubbinsPanelView.new(), GubbinsOverlay.new()])
	if not args.has("--guide-off") and not args.has("--diagnose-off"):
		var view := GubbinsFindingsView.new()
		view.guidebook = _guidebook()
		view.diagnosis = _diagnosis()
		views.append(view)
	return views


## A diagnosis with one finding, so that the view has a row, its detail with a link, and a prompt.
static func _diagnosis() -> GubbinsDiagnosis:
	var metrics := GubbinsScriptedMetrics.new()
	metrics.values = {"gpu": 15.0}
	var rule := GubbinsRule.new()
	rule.id = "TEST-THEME-001"
	rule.title = &"Title"
	rule.trigger = "gpu > 10"
	rule.guidance_id = &"test.theme"
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.metrics = metrics
	diagnosis.rules = [rule] as Array[GubbinsRule]
	return diagnosis


## The guidance of that finding, with a link.
static func _guidebook() -> GubbinsGuidebook:
	var guidance := GubbinsGuidance.new()
	guidance.id = &"test.theme"
	guidance.title = "Title"
	guidance.meaning = "What it means."
	guidance.causes = PackedStringArray(["A cause."])
	var link := GubbinsGuidanceLink.new()
	link.title = "A page"
	link.url = "https://docs.godotengine.org/en/stable/"
	guidance.links = [link] as Array[GubbinsGuidanceLink]
	var book := GubbinsGuidebook.new()
	book.guidance = [guidance] as Array[GubbinsGuidance]
	return book


func _check_view(checks: Checks, tree: SceneTree, view: Control, loud: LoudTheme) -> void:
	var type := view.get_class()
	checks.expect(view.theme == GubbinsHost.get_installed().suite_theme(), "a shown %s has the theme of the suite" % type)
	_add_tooltip(view)
	if view is GubbinsFindingsView:
		view.diagnosis.evaluate(Time.get_ticks_usec() + 1_000_000)
		var findings: Array = view.get_shown_findings()
		checks.expect_eq(findings.size(), 1, "the view lists the finding")
		if not findings.is_empty():
			view.select_finding(findings[0])
			checks.expect(not view.find_children("*", "LinkButton", true, false).is_empty(), "the detail has a link")
			_check_row_height(checks, view)
			view.copy_prompt(findings[0])
			_open_menus(view)
	await Checks.frames(tree, 2)
	checks.expect_eq(loud.leaks_of(view), PackedStringArray(), "no item of a control in a %s is the game's" % type)
	if view is GubbinsFindingsView and view.get_preview() != null:
		await _check_preview(checks, tree, view.get_preview(), loud)
	view.theme = loud.theme
	await Checks.frames(tree, 2)
	checks.expect(view.theme == GubbinsHost.get_installed().suite_theme(),
			"a theme that the game sets on a %s gives way to the theme of the suite" % type)
	checks.expect_eq(loud.leaks_of(view), PackedStringArray(), "and no item of it stays in the %s" % type)


## An open preview that the game gives a theme.
func _check_preview(checks: Checks, tree: SceneTree, preview: GubbinsPromptPreview, loud: LoudTheme) -> void:
	preview.theme = loud.theme
	await Checks.frames(tree, 2)
	checks.expect(preview.theme == GubbinsHost.get_installed().suite_theme(),
			"a theme that the game sets on an open preview gives way to the theme of the suite")
	checks.expect_eq(loud.leaks_of(preview), PackedStringArray(), "and no item of it stays in the preview")
	preview.hide()


## A row that was taller for a moment (measured with another font, or before its text got shorter) shrinks back.
func _check_row_height(checks: Checks, view: GubbinsFindingsView) -> void:
	var box := view.find_child("Box", true, false) as Control
	var height := box.get_combined_minimum_size().y
	box.custom_minimum_size.y = height + 40.0
	box.get_combined_minimum_size()
	box.minimum_size_changed.emit()
	box.custom_minimum_size.y = 0.0
	box.minimum_size_changed.emit()
	checks.expect_eq(box.size.y, height, "a row that was taller for a moment is as high as its content again")


## The tooltip that the engine makes for `view`: a child of the control, with these two type variations.
static func _add_tooltip(view: Control) -> void:
	var panel := PopupPanel.new()
	panel.theme_type_variation = &"TooltipPanel"
	var label := Label.new()
	label.theme_type_variation = &"TooltipLabel"
	panel.add_child(label)
	view.add_child(panel, false, Node.INTERNAL_MODE_FRONT)


## Makes the menu of each text in `node`, which the engine makes at the first ask. A menu has a text of its own, with a
## menu that nobody opens.
static func _open_menus(node: Node) -> void:
	if node is PopupMenu:
		return
	if node is TextEdit or node is LineEdit:
		node.get_menu()
	for child in node.get_children(true):
		_open_menus(child)


## The options that are gone take a value and change nothing.
func _check_gone(checks: Checks, host: OldHost, loud: LoudTheme) -> void:
	var before := host.suite_theme()
	var text := host.colour(&"text")
	host.ui_theme = loud.theme
	host.use_project_theme = true
	host.palette = Resource.new()
	checks.expect(host.ui_theme == null and host.palette == null and not host.use_project_theme,
			"an option that is gone reads as if no game had set it")
	checks.expect(host.get_default_ui_theme() == before, "the old name of the theme gives the theme of the suite")
	host.hide_tooltip()
	checks.expect(host.suite_theme() == before, "an option that is gone does not change the theme")
	checks.expect_eq(host.colour(&"text"), text, "or a colour")
	checks.expect(not host.show_tooltip("text", Rect2()), "and a host shows no tooltip of the suite")
