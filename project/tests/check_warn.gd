## The autoload that warns while a game runs (addons/gubbins/tools/warn.gd). The regressions it catches: a rule of the game that is not
## heard, a warning for a core rule that nobody asked for, and a recording that goes on once the node is gone.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Warn := preload("res://addons/gubbins/tools/warn.gd")
const PACKS := "gubbins/rules/packs"
const FOLDER := "user://gubbins/checks/warn_rules"
const WAIT_FRAMES := 600


func run(checks: Checks, tree: SceneTree) -> void:
	for argument in OS.get_cmdline_user_args():
		if argument.ends_with("-off") or argument == "--expect-stale":
			return
	var rule := GubbinsRule.new()
	rule.id = "TEST-WARN-001"
	rule.title = &"The check ran"
	rule.trigger = "scope.check.warn.worst > 0ms and scope.check.warn.active > 0ms"
	rule.evidence = PackedStringArray(["scope.check.warn.calls"])
	DirAccess.make_dir_recursive_absolute(FOLDER)
	checks.expect_eq(ResourceSaver.save(rule, FOLDER + "/warn.tres"), OK, "the rule is saved")
	var before: Variant = ProjectSettings.get_setting(PACKS)
	ProjectSettings.set_setting(PACKS, PackedStringArray([FOLDER]))
	var warn: Node = Warn.new()
	var texts: Array[String] = []
	warn.connect(&"warned", func(text: String) -> void: texts.append(text))
	tree.root.add_child(warn)
	for _frame in WAIT_FRAMES:
		GubbinsScope.begin(&"check.warn")
		OS.delay_usec(200)
		GubbinsScope.end()
		await tree.process_frame
		if not texts.is_empty():
			break
	checks.expect(texts.size() == 1 and texts[0].begins_with("TEST-WARN-001: The check ran. scope.check.warn.calls = "),
			"a rule of the game warns, with its evidence, and no core rule does (%s)" % [texts])
	warn.free()
	checks.expect(not GubbinsScope.is_recording(), "a node that is gone holds nothing")
	ProjectSettings.set_setting(PACKS, before)
	DirAccess.remove_absolute(FOLDER + "/warn.tres")
	DirAccess.remove_absolute(FOLDER)
