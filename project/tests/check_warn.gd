## The autoload that warns while a game runs (addons/gubbins/tools/warn.gd). The regressions it catches: a rule of the game that is not
## heard, a warning for a core rule that nobody asked for, and a recording that goes on once the node is gone.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Warn := preload("res://addons/gubbins/tools/warn.gd")
const PACKS := "gubbins/rules/packs"
const FOLDER := "user://gubbins/checks/warn_rules"
const CORE_RULE := "CPU-SCRIPT-001"
## The core rule must hold for 3 s.
const LONGEST_MSEC := 20_000
const CHECK_RULES := "res://addons/gubbins/tools/check_rules.gd"


func run(checks: Checks, tree: SceneTree) -> void:
	for argument in OS.get_cmdline_user_args():
		if argument.ends_with("-off") or argument == "--expect-stale":
			return
	var rule := GubbinsRule.new()
	rule.id = "TEST-WARN-001"
	rule.title = &"The check ran"
	rule.trigger = "scope.check.warn.worst > 0ms and scope.check.warn.active > 0ms"
	rule.evidence = PackedStringArray(["scope.check.warn.worst", "scope.check.warn.calls"])
	DirAccess.make_dir_recursive_absolute(FOLDER)
	checks.expect_eq(ResourceSaver.save(rule, FOLDER + "/warn.tres"), OK, "the rule is saved")
	var before: Variant = ProjectSettings.get_setting(PACKS)
	ProjectSettings.set_setting(PACKS, PackedStringArray([FOLDER]))
	var warn: Node = Warn.new()
	var texts: Array[String] = []
	warn.connect(&"warned", func(text: String) -> void: texts.append(text))
	tree.root.add_child(warn)
	# Any script is too slow for this, so a core rule finds a problem too.
	var host := GubbinsHost.get_installed()
	var budgets: GubbinsBudget = host.budgets
	var low: GubbinsBudget = budgets.duplicate(true)
	var tiers: Dictionary = low.tiers.duplicate(true)
	for tier: StringName in tiers:
		tiers[tier][&"process_ms"] = 0.0001
	low.tiers = tiers
	host.budgets = low
	var until := Time.get_ticks_msec() + LONGEST_MSEC
	while Time.get_ticks_msec() < until and not (_has_core_finding(warn) and not texts.is_empty()):
		GubbinsScope.begin(&"check.warn")
		OS.delay_usec(200)
		GubbinsScope.end()
		await tree.process_frame
	host.budgets = budgets
	checks.expect(_has_core_finding(warn), "a core rule has a finding")
	var expected := RegEx.create_from_string("^TEST-WARN-001: The check ran\\. Limit: scope\\.check\\.warn\\.worst > 0ms and scope\\.check\\.warn\\.active > 0ms\\."
			+ " scope\\.check\\.warn\\.worst = \\d+\\.\\d\\d ms\\. scope\\.check\\.warn\\.calls = \\d+\\.\\d\\d calls a frame, over all frames\\.$")
	checks.expect(texts.size() == 1 and expected.search(texts[0]) != null,
			"a rule of the game warns, with its limit and its evidence with units, and no core rule does (%s)" % [texts])
	warn.free()
	checks.expect(not GubbinsScope.is_recording(), "a node that is gone holds nothing")
	ProjectSettings.set_setting(PACKS, before)
	await _expect_code(checks, tree, 0, "rules that are correct pass")
	rule.trigger = "scope.check.warn.worst >"
	checks.expect_eq(ResourceSaver.save(rule, FOLDER + "/warn.tres"), OK, "the rule with a fault is saved")
	await _expect_code(checks, tree, 1, "a rule with a fault does not")
	DirAccess.remove_absolute(FOLDER + "/warn.tres")
	DirAccess.remove_absolute(FOLDER)


func _has_core_finding(warn: Node) -> bool:
	return (warn.get(&"_diagnosis") as GubbinsDiagnosis).get_findings().any(func(finding: GubbinsFinding) -> bool:
		return finding.get_rule_id() == CORE_RULE)


func _expect_code(checks: Checks, tree: SceneTree, code: int, what: String) -> void:
	var process := GubbinsChildEngine.start(ProjectSettings.globalize_path("res://"), CHECK_RULES, PackedStringArray([FOLDER]))
	if await Checks.child_ended(tree, process, 60):
		checks.expect_eq(OS.get_process_exit_code(process), code, what)
	else:
		checks.fail(what + ": the script did not end")
