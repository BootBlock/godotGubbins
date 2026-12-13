## The modules: the core is compiled in and runs whatever its setting, and a module not compiled in never runs.
extends RefCounted

const Checks := preload("res://tests/checks.gd")


func run(checks: Checks, _tree: SceneTree) -> void:
	var compiled := GubbinsModules.get_compiled()
	checks.expect(compiled.has("core"), "the core is compiled in")
	checks.expect(GubbinsModules.is_enabled("core"), "the core runs")
	checks.expect(not ProjectSettings.has_setting("gubbins/modules/core/enabled"), "the core has no switch")
	checks.expect(not GubbinsModules.is_enabled("not a module"), "a module not compiled in does not run")
	for name in compiled:
		if name == "core":
			continue
		var setting := "gubbins/modules/%s/enabled" % name
		checks.expect(ProjectSettings.has_setting(setting), "%s has its switch, %s" % [name, setting])
		checks.expect_eq(GubbinsModules.is_enabled(name), bool(ProjectSettings.get_setting(setting)) and
				GubbinsModules.get_blocked_by(name).is_empty(), "%s runs as its switch and its needs say" % name)
