## The suite's default UI theme and the order that picks the theme its controls wear. The regressions each check
## catches: a shipped theme whose role bindings name a colour it does not have or a role the palette does not know; a
## colour left as the magenta of a missing role in any shipped palette; a painted theme that does not follow the
## palette (the light palette's text shown in the dark one's colour); painting that changes the shipped file's own
## theme; a shipped file whose unpainted colours drift from the default palette; a painted theme kept after the host's
## colours changed, or painted again when nothing changed; and an override order other than the host's
## `_suite_theme`, then its `ui_theme`, then the game's own theme when it opts in, then the shipped one. On the views:
## a view that does not wear the host's theme, that replaces a theme the game set on it, that restyles the game's own
## control around it, that keeps an old theme after the host changed, that does not take the host's again when the
## game clears its own, or that takes a copy of the shipped theme (saved in a scene, or duplicated) for the game's;
## and a preview that hides a theme the game set on its view, that loses the host's when the game set none, or that
## does not follow a host changed while it is open.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const PALETTES := ["res://addons/gubbins/themes/high_contrast.tres", "res://addons/gubbins/themes/light.tres"]
const MAGENTA := Color(1, 0, 1, 1)
const SHIPPED := "res://addons/gubbins/themes/ui_default.tres"


class ThemedHost extends GubbinsHost:
	var given: Theme

	func _suite_theme() -> Theme:
		return given


func run(checks: Checks, tree: SceneTree) -> void:
	var template: Theme = load(SHIPPED) if ResourceLoader.exists(SHIPPED) else null
	checks.expect(template != null, "the shipped UI theme loads")
	if template == null:
		return
	_check_bindings(checks, template)
	_check_palettes(checks, template)
	_check_order(checks)
	await _check_views(checks, tree)


func _check_bindings(checks: Checks, template: Theme) -> void:
	checks.expect_eq(GubbinsUiTheme.faults(template), PackedStringArray(), "every binding of the shipped theme paints")
	var roles := GubbinsUiTheme.roles(template)
	checks.expect(roles.size() >= 5, "the shipped theme binds its colours to the palette's roles")
	var known := GubbinsPalette.get_default_roles()
	for role in roles:
		checks.expect(known.has(role), "the shipped theme's role %s is one of the default palette's" % role)
	var broken := Theme.new()
	broken.set_color(&"font_color", &"Label", Color.WHITE)
	broken.set_meta(&"gubbins_roles", {
		"Label/colors/font_color": {"role": &"text"},
		"Label/colors/no_such_colour": {"role": &"text"},
		"Label/styles/normal:bg_color": {"role": &"text"},
		"Button/colors/font_color": {"mix": &"text"},
	})
	checks.expect_eq(GubbinsUiTheme.faults(broken).size(), 3,
			"a binding to a missing colour, a missing style box or a recipe with no role is a fault")


## Every colour of `theme` a control can show: its colour items and the colours of its style boxes, by name.
static func _colours_of(theme: Theme) -> Dictionary:
	var found := {}
	for type in theme.get_color_type_list():
		for name in theme.get_color_list(type):
			found["%s/colors/%s" % [type, name]] = theme.get_color(name, type)
	for type in theme.get_stylebox_type_list():
		for name in theme.get_stylebox_list(type):
			var box := theme.get_stylebox(name, type)
			var key := "%s/styles/%s:" % [type, name]
			if box is StyleBoxFlat:
				found[key + "bg_color"] = box.bg_color
				found[key + "border_color"] = box.border_color
				found[key + "shadow_color"] = box.shadow_color
			elif box is StyleBoxLine:
				found[key + "color"] = box.color
	return found


func _check_palettes(checks: Checks, template: Theme) -> void:
	var before := _colours_of(template)
	var default_host := GubbinsHost.new()
	var painted := default_host.get_default_ui_theme()
	checks.expect(painted != null and painted != template, "the default host paints a copy of the shipped theme")
	var drift := PackedStringArray()
	for key: String in before:
		if not _colours_of(painted)[key].is_equal_approx(before[key]):
			drift.append(key)
	checks.expect_eq(drift, PackedStringArray(), "the shipped theme's own colours are the default palette's")
	for path: String in PALETTES:
		var host := GubbinsHost.new()
		host.palette = load(path)
		var colours := _colours_of(host.get_default_ui_theme())
		var magenta := PackedStringArray()
		for key: String in colours:
			if colours[key] == MAGENTA:
				magenta.append(key)
		checks.expect_eq(magenta, PackedStringArray(), "no colour of the theme painted for %s is a missing role's" %
				path.get_file())
		checks.expect(colours["Label/colors/font_color"].is_equal_approx(host.colour(&"text")),
				"the theme painted for %s takes its text colour" % path.get_file())
	checks.expect_eq(_colours_of(template), before, "painting leaves the shipped theme as it was")


func _check_order(checks: Checks) -> void:
	var host := GubbinsHost.new()
	var shipped := host.suite_theme()
	checks.expect(shipped != null and shipped == host.get_default_ui_theme(),
			"a host that gives no theme gives the shipped one")
	checks.expect(host.get_default_ui_theme() == shipped, "the shipped theme is painted once, then kept")
	host.palette = load(PALETTES[1])
	var repainted := host.suite_theme()
	checks.expect(repainted != shipped and repainted.get_color(&"font_color", &"Label").is_equal_approx(
			host.colour(&"text")), "a new palette paints the shipped theme again in its colours")
	host.use_project_theme = true
	checks.expect(host.suite_theme() == null, "a host that opts in leaves the suite to the game's own theme")
	var own := Theme.new()
	host.ui_theme = own
	checks.expect(host.suite_theme() == own, "a host's own theme comes before the game's and the shipped one")
	var scripted := ThemedHost.new()
	scripted.ui_theme = Theme.new()
	scripted.given = Theme.new()
	checks.expect(scripted.suite_theme() == scripted.given, "a script host's _suite_theme comes before all")


func _check_views(checks: Checks, tree: SceneTree) -> void:
	var args := OS.get_cmdline_user_args()
	var previous := GubbinsHost.get_installed()
	var host := GubbinsHost.new()
	GubbinsHost.install(host)
	var game := PanelContainer.new()
	var game_theme := Theme.new()
	game.theme = game_theme
	tree.root.add_child(game)
	var views: Array[Control] = []
	if not args.has("--guide-off") and not args.has("--diagnose-off"):
		var view := GubbinsFindingsView.new()
		view.diagnosis = GubbinsDiagnosis.new()
		views.append(view)
	if not args.has("--redline-off"):
		views.append(GubbinsOverlay.new())
	for view in views:
		game.add_child(view)
	await Checks.frames(tree, 2)
	for view in views:
		checks.expect(view.theme != null and view.theme == host.suite_theme(),
				"a shown %s wears the host's theme" % view.get_class())
	checks.expect(game.theme == game_theme, "the game's own control keeps its theme")
	for view in views:
		if view is GubbinsFindingsView:
			var frame: StyleBox = host.suite_theme().get_stylebox(&"panel", &"GubbinsFindingsView")
			var content := view.get_child(0, true) as Control
			checks.expect(content.position == Vector2(frame.get_margin(SIDE_LEFT), frame.get_margin(SIDE_TOP)),
					"a findings view keeps its content inside its theme frame's margins (%s)" % content.position)
	host.palette = load(PALETTES[1])
	for view in views:
		checks.expect(view.theme == host.suite_theme(), "a %s takes the theme of a changed host" % view.get_class())
	host.use_project_theme = true
	for view in views:
		checks.expect(view.theme == null, "a %s left to the game's theme wears none of its own" % view.get_class())
	host.use_project_theme = false
	var chosen := Theme.new()
	for view in views:
		view.theme = chosen
	host.palette = load(PALETTES[0])
	for view in views:
		checks.expect(view.theme == chosen, "a theme the game set on a %s is kept" % view.get_class())
	for view in views:
		view.theme = null
	await tree.process_frame
	for view in views:
		checks.expect(view.theme == host.suite_theme(),
				"a shown %s takes the host's theme again when the game clears its own" % view.get_class())
		if view.get_child_count(true) > 0:
			var child := view.get_child(0, true) as Control
			checks.expect(child.get_theme_font_size(&"font_size", &"Label") ==
					host.suite_theme().get_font_size(&"font_size", &"Label"),
					"and the controls inside a %s take it too" % view.get_class())
	# A copy of the shipped theme (a scene saved with it, a duplicated view) is still the suite's, not the game's.
	var copies: Array[Control] = []
	for view in views:
		var copy: Control = view.duplicate()
		var saved: Control = view.duplicate()
		saved.theme = host.suite_theme().duplicate()
		copies.append_array([copy, saved])
	for copy in copies:
		game.add_child(copy)
	await Checks.frames(tree, 2)
	host.palette = load(PALETTES[1])
	for copy in copies:
		checks.expect(copy.theme == host.suite_theme(),
				"a %s that wears a copy of the shipped theme follows the host" % copy.get_class())
	if not views.is_empty() and views[0] is GubbinsFindingsView:
		await _check_preview_theme(checks, views[0], host)
	game.queue_free()
	GubbinsHost.install(previous)
	await tree.process_frame


## The preview of `view`, opened by its Copy while the view wears a theme of the game's and while it does not.
func _check_preview_theme(checks: Checks, view: GubbinsFindingsView, host: GubbinsHost) -> void:
	var metrics := GubbinsScriptedMetrics.new()
	metrics.values = {"gpu": 15.0}
	var rule := GubbinsRule.new()
	rule.id = "TEST-THEME-001"
	rule.title = &"Title"
	rule.trigger = "gpu > 10"
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.metrics = metrics
	diagnosis.rules = [rule] as Array[GubbinsRule]
	view.diagnosis = diagnosis
	diagnosis.evaluate(Time.get_ticks_usec() + 1_000_000)
	var findings := view.get_shown_findings()
	checks.expect_eq(findings.size(), 1, "the view lists the finding whose prompt is previewed")
	if findings.is_empty():
		return
	var game_size := 37
	var game_theme := Theme.new()
	game_theme.set_font_size(&"font_size", &"Button", game_size)
	view.theme = game_theme
	view.copy_prompt(findings[0])
	var preview := view.get_preview()
	checks.expect(preview.visible and preview.theme == null and
			preview.get_ok_button().get_theme_font_size(&"font_size") == game_size,
			"a theme the game set on a findings view reaches its preview")
	view.theme = null
	await view.get_tree().process_frame
	checks.expect(preview.theme == host.suite_theme(), "an open preview takes the host's theme when the game's goes")
	var game_label := Theme.new()
	game_label.set_font_size(&"font_size", &"Label", game_size)
	preview.theme = game_label
	preview.theme = null
	await view.get_tree().process_frame
	var size_label := preview.find_child("Size", true, false) as Label
	checks.expect(preview.theme == host.suite_theme() and size_label.get_theme_font_size(&"font_size") ==
			host.suite_theme().get_font_size(&"font_size", &"GubbinsMeta"),
			"an open preview and its controls take the host's theme again when the game clears its own")
	host.palette = load(PALETTES[0])
	checks.expect(preview.theme == host.suite_theme(), "an open preview follows a changed host")
	view.theme = Theme.new()
	checks.expect(preview.theme == null, "an open preview leaves its theme to one the game then sets on its view")
	var own := Theme.new()
	preview.theme = own
	view.theme = null
	preview.hide()
	view.copy_prompt(findings[0])
	checks.expect(preview.theme == own, "a theme the game set on the preview itself is kept")
	preview.hide()
