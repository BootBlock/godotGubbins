## Diagnose, the rules engine at work. The regressions each check catches: a class or a Project Setting not registered;
## a diagnosis that works while unheld (a frame signal connected, a probe on, a source shown) or leaves work behind
## after its last holder lets go; a rule fed by a scripted source that does not raise after its sustain window, does
## not resolve, captures the wrong evidence, ranks by anything but its cost, or fires on an unmeasured metric; a
## faulty rule that loads, or whose fault is not reported with its id, field and column; an override in the Project
## Settings that does not apply; a pack folder that is not read, or a file in it that is not a rule passing in
## silence; the core pack, which must load first; a reload that drops a standing finding of a rule it no longer
## loads without resolving it, or raises again one whose rule it keeps; and the live metrics, which must raise a rule on
## the frame's own mean and on the "Bound by" verdict.
## Run with `-- --diagnose-off` (and `gubbins/modules/diagnose/enabled=false` in override.cfg) to check the
## switched-off module instead: then a diagnosis must do nothing at all.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const CoreRules := preload("res://tests/check_core_rules.gd")
const Proofs := preload("res://diagnose/proofs.gd")
const PACK := "res://tests/rules"
const PACKS_SETTING := "gubbins/rules/packs"
const OVERRIDES_SETTING := "gubbins/rules/overrides"
const SECOND := 1_000_000
## How long the live checks wait at most for a rule to raise: past the first diagnose window, and past the first
## "Bound by" verdict (2.5 seconds) and the window after it.
const LIVE_SECONDS := 1.5
const VERDICT_SECONDS := 4.5


## A source of one row, counting its samples.
class TestSource extends GubbinsSource:
	var samples := 0

	func _get_rows() -> Array[GubbinsRowSpec]:
		var row := GubbinsRowSpec.new()
		row.id = &"enemies"
		row.label_key = &"Enemies"
		row.unit = GubbinsRowSpec.UNIT_COUNT
		return [row]

	func _sample(_now_usec: int) -> PackedFloat64Array:
		samples += 1
		return PackedFloat64Array([12.0])


func run(checks: Checks, tree: SceneTree) -> void:
	if OS.get_cmdline_user_args().has("--diagnose-off"):
		await _check_switched_off(checks, tree)
		return
	checks.expect(GubbinsModules.is_enabled("diagnose"), "Diagnose runs by default")
	checks.expect(ProjectSettings.has_setting(PACKS_SETTING), "the packs setting is declared")
	checks.expect(ProjectSettings.has_setting(OVERRIDES_SETTING), "the overrides setting is declared")
	_check_scripted(checks)
	_check_faults(checks)
	_check_overrides(checks)
	_check_pack(checks)
	_check_reload_resolves(checks)
	await _check_zero_while_unheld(checks, tree)
	await _check_live(checks, tree)


## A rule of `id` that fires on `trigger`, costing `cost`, capturing `evidence`.
static func _rule(id: String, trigger: String, cost := "", evidence := PackedStringArray()) -> GubbinsRule:
	var rule := GubbinsRule.new()
	rule.id = id
	rule.title = StringName(id)
	rule.trigger = trigger
	rule.cost = cost
	rule.evidence = evidence
	return rule


## A diagnosis of `rules` over scripted `values`.
static func _diagnosis_of(rules: Array[GubbinsRule], values: Dictionary) -> GubbinsDiagnosis:
	var diagnosis := GubbinsDiagnosis.new()
	var metrics := GubbinsScriptedMetrics.new()
	metrics.values = values
	diagnosis.metrics = metrics
	diagnosis.rules = rules
	return diagnosis


func _check_scripted(checks: Checks) -> void:
	var rules: Array[GubbinsRule] = [
		_rule("TEST-GPU-001", "gpu > budget.gpu_ms for 2s", "gpu - budget.gpu_ms", PackedStringArray(["gpu", "draw_calls"])),
		_rule("TEST-SCRIPT-001", "process.mean > budget.process_ms", "process.mean - budget.process_ms"),
		_rule("TEST-UNMEASURED-001", "not orphan_nodes < 10"),
	]
	var diagnosis := _diagnosis_of(rules, {"gpu": 15.0, "budget.gpu_ms": 12.0, "draw_calls": 900,
			"process.mean": 4.5, "budget.process_ms": 4.0, "orphan_nodes": NAN})
	checks.expect_eq(diagnosis.get_rule_ids(), PackedStringArray(["TEST-GPU-001", "TEST-SCRIPT-001",
			"TEST-UNMEASURED-001"]), "the rules load in order")
	checks.expect(diagnosis.get_problems().is_empty(), "the rules load with no fault (%s)" % diagnosis.get_problems())
	var raised: Array[GubbinsFinding] = []
	var resolved: Array[GubbinsFinding] = []
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void: raised.append(finding))
	diagnosis.finding_resolved.connect(func(finding: GubbinsFinding) -> void: resolved.append(finding))

	diagnosis.evaluate(SECOND)
	checks.expect_eq(raised.size(), 1, "a rule without a sustain window raises at the first window that holds")
	checks.expect_eq(raised[0].get_rule_id() if not raised.is_empty() else "", "TEST-SCRIPT-001", "the script rule")
	diagnosis.metrics.set_value("draw_calls", 950)
	diagnosis.evaluate(2 * SECOND)
	checks.expect_eq(raised.size(), 2, "a rule with `for 2s` raises at its second window in a row")
	var gpu: GubbinsFinding = raised[1] if raised.size() > 1 else null
	checks.expect(gpu != null and gpu.get_evidence() == {"gpu": 15.0, "draw_calls": 950.0},
			"the evidence is captured as it was raised (%s)" % (gpu.get_evidence() if gpu != null else {}))
	checks.expect(gpu != null and gpu.get_severity() == GubbinsRule.SEVERITY_WARNING and not gpu.is_resolved(),
			"a raised finding stands, at its rule's severity")
	var findings := diagnosis.get_findings()
	checks.expect(findings.size() == 2 and findings[0].get_rule_id() == "TEST-GPU-001" and
			findings[1].get_rule_id() == "TEST-SCRIPT-001", "the findings rank by their cost (3 ms before 0.5 ms)")

	diagnosis.metrics.set_value("process.mean", 1.0)
	diagnosis.evaluate(3 * SECOND)
	checks.expect_eq(resolved.size(), 1, "a rule without a sustain window resolves at the first window that lapses")
	checks.expect(not resolved.is_empty() and resolved[0] == raised[0] and resolved[0].is_resolved(),
			"the resolved finding is the one raised, marked resolved")
	diagnosis.metrics.set_value("gpu", 20.0)
	diagnosis.evaluate(4 * SECOND)
	checks.expect_near(gpu.get_cost_ms() if gpu != null else 0.0, 8.0, 0.0001, "a standing finding's cost follows")
	for finding in raised:
		checks.expect(finding.get_rule_id() != "TEST-UNMEASURED-001", "an unmeasured metric never raises a rule")


func _check_faults(checks: Checks) -> void:
	var rules: Array[GubbinsRule] = [
		_rule("TEST-BAD-001", "frame.mean > nope"),
		_rule("TEST-BAD-002", "frame.mean > 1", "frame.mean for 2s"),
		_rule("TEST-GOOD-001", "frame.mean > 1"),
	]
	var diagnosis := _diagnosis_of(rules, {"frame.mean": 2.0})
	checks.expect_eq(diagnosis.get_rule_ids(), PackedStringArray(["TEST-GOOD-001"]), "only the sound rule loads")
	checks.expect_eq(diagnosis.get_problems(), PackedStringArray([
			"TEST-BAD-001: trigger, column 14: unknown metric 'nope'",
			"TEST-BAD-002: cost, column 12: only a trigger has a 'for' clause",
	]), "each fault names its rule, its field and its column")


func _check_overrides(checks: Checks) -> void:
	var before: Variant = ProjectSettings.get_setting(OVERRIDES_SETTING)
	ProjectSettings.set_setting(OVERRIDES_SETTING, {"TEST-OFF-001": "off", "TEST-LOUD-001": "critical",
			"TEST-GONE-001": "off", "TEST-ODD-001": "loud"})
	var quiet := _rule("TEST-QUIET-001", "1")
	quiet.enabled = false
	var rules: Array[GubbinsRule] = [_rule("TEST-OFF-001", "1"), _rule("TEST-LOUD-001", "1"), quiet]
	var diagnosis := _diagnosis_of(rules, {})
	checks.expect_eq(diagnosis.get_rule_ids(), PackedStringArray(["TEST-LOUD-001"]),
			"an override turns a rule off; a rule off by default stays off")
	checks.expect_eq(diagnosis.get_skipped_ids(), PackedStringArray(["TEST-OFF-001", "TEST-QUIET-001"]),
			"the rules left out are listed")
	var raised: Array[GubbinsFinding] = []
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void: raised.append(finding))
	diagnosis.evaluate(SECOND)
	checks.expect(raised.size() == 1 and raised[0].get_severity() == GubbinsRule.SEVERITY_CRITICAL,
			"an override's severity is the finding's")
	var problems := diagnosis.get_problems()
	checks.expect(problems.has("TEST-ODD-001: override: 'loud' is not off, on, info, warning or critical"),
			"an override that is not one is reported (%s)" % problems)
	checks.expect(problems.has("TEST-GONE-001: override: the override names no rule"),
			"an override of no rule is reported")
	ProjectSettings.set_setting(OVERRIDES_SETTING, before)


func _check_pack(checks: Checks) -> void:
	var before: Variant = ProjectSettings.get_setting(PACKS_SETTING)
	ProjectSettings.set_setting(PACKS_SETTING, PackedStringArray([PACK, "res://tests/no_such_pack"]))
	var diagnosis := GubbinsDiagnosis.new()
	var metrics := GubbinsScriptedMetrics.new()
	var values := CoreRules.CLEAN.duplicate()
	values.merge({"frame.mean": 20.0, "budget.frame_ms": 16.67}, true)
	metrics.values = values
	diagnosis.metrics = metrics
	var ids := diagnosis.get_rule_ids()
	var core := ids.slice(0, ids.size() - 2)
	core.append_array(diagnosis.get_skipped_ids())
	core.sort()
	var expected_core := Proofs.rule_ids(false)
	expected_core.sort()
	checks.expect_eq(core, expected_core, "the core pack loads first, each rule loaded or left out where it applies")
	checks.expect_eq(ids.slice(ids.size() - 2), PackedStringArray(["TEST-PACK-001", "TEST-PACK-002"]),
			"a project pack's rules load after it, in the order of their files")
	var problems := diagnosis.get_problems()
	checks.expect(problems.has("res://tests/rules/not_a_rule.tres: pack: the file is not a GubbinsRule"),
			"a file in a pack that is not a rule is reported (%s)" % problems)
	checks.expect(problems.has("res://tests/no_such_pack: pack: the pack folder does not exist"),
			"a pack folder that does not exist is reported")
	checks.expect_eq(problems.size(), 2, "the core pack loads with no fault (%s)" % problems)
	diagnosis.evaluate(SECOND)
	checks.expect_eq(diagnosis.get_findings().size(), 1, "a pack's rule fires on its trigger")
	ProjectSettings.set_setting(PACKS_SETTING, before)


func _check_reload_resolves(checks: Checks) -> void:
	var kept := _rule("TEST-KEPT-001", "1")
	var rules: Array[GubbinsRule] = [kept, _rule("TEST-GONE-001", "1"), _rule("TEST-OFF-001", "1")]
	var diagnosis := _diagnosis_of(rules, {})
	var raised: Array[GubbinsFinding] = []
	var resolved: Array[GubbinsFinding] = []
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void: raised.append(finding))
	diagnosis.finding_resolved.connect(func(finding: GubbinsFinding) -> void: resolved.append(finding))
	diagnosis.evaluate(SECOND)
	checks.expect_eq(raised.size(), 3, "three findings stand")
	var off := _rule("TEST-OFF-001", "1")
	off.enabled = false
	diagnosis.rules = [kept, off] as Array[GubbinsRule]
	diagnosis.reload()
	var resolved_ids := resolved.map(func(finding: GubbinsFinding) -> String: return finding.get_rule_id())
	checks.expect_eq(resolved_ids, ["TEST-GONE-001", "TEST-OFF-001"],
			"a reload resolves the findings of the rules it removed or turned off")
	checks.expect(resolved.all(func(finding: GubbinsFinding) -> bool:
			return finding.is_resolved() and finding.get_resolved_usec() == SECOND),
			"each is resolved at the end of the last evaluation")
	checks.expect(diagnosis.get_findings().size() == 1 and diagnosis.get_findings()[0] == raised[0],
			"the finding of a rule it kept stands on")
	diagnosis.evaluate(2 * SECOND)
	checks.expect(raised.size() == 3 and resolved.size() == 2, "a kept finding is neither raised nor resolved again")


func _check_zero_while_unheld(checks: Checks, tree: SceneTree) -> void:
	var source := TestSource.new()
	GubbinsFigures.register_source(&"diagnosed", source)
	var probes := GubbinsProbes.new()
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.probes = probes
	var rules: Array[GubbinsRule] = [_rule("TEST-HOLD-001", "frame.mean > 0 and gpu >= 0 and diagnosed/enemies > 0")]
	diagnosis.rules = rules
	var connections := Checks.frame_connections(tree)
	diagnosis.reload()
	await Checks.frames(tree, 3)
	checks.expect(diagnosis.get_problems().is_empty(), "the held rule loads (%s)" % diagnosis.get_problems())
	checks.expect(not diagnosis.is_held(), "a diagnosis is not held until acquired")
	checks.expect(not probes.is_any_on(), "an unheld diagnosis holds no probe")
	checks.expect(not source.is_shown(), "an unheld diagnosis shows no source")
	checks.expect_eq(Checks.frame_connections(tree), connections, "an unheld diagnosis connects to no frame signal")
	checks.expect_eq(source.samples, 0, "an unheld diagnosis samples no source")

	checks.expect(diagnosis.acquire(), "a diagnosis is acquired while its module runs")
	await Checks.frames(tree, 3)
	checks.expect(probes.is_sampler_on(), "a held diagnosis whose rules read the frame holds the sampler")
	checks.expect_eq(probes.get_render_time_viewport_count(), 1, "a held diagnosis that reads the GPU measures it")
	checks.expect(source.is_shown() and source.samples > 0, "a held diagnosis shows and samples the source it reads")
	checks.expect(diagnosis.acquire(), "a second holder")
	diagnosis.release()
	checks.expect(probes.is_sampler_on(), "one holder letting go leaves the other's work running")

	diagnosis.release()
	await Checks.frames(tree, 2)
	var sampled := source.samples
	await Checks.frames(tree, 3)
	checks.expect(not diagnosis.is_held(), "the last holder let go")
	checks.expect(not probes.is_any_on(), "a released diagnosis holds no probe")
	checks.expect(not source.is_shown(), "a released diagnosis shows no source")
	checks.expect_eq(source.samples, sampled, "a released diagnosis samples nothing")
	checks.expect_eq(Checks.frame_connections(tree), connections, "a released diagnosis leaves no frame signal connected")
	GubbinsFigures.unregister_source(&"diagnosed")


## Waits until `diagnosis` has raised the finding of `id`, or `seconds` have passed, and answers whether it did.
static func _raised_within(tree: SceneTree, diagnosis: GubbinsDiagnosis, id: String, seconds: float) -> bool:
	var started := Time.get_ticks_usec()
	while Time.get_ticks_usec() - started < seconds * 1_000_000.0:
		await tree.process_frame
		for finding: GubbinsFinding in diagnosis.get_findings():
			if finding.get_rule_id() == id:
				return true
	return false


func _check_live(checks: Checks, tree: SceneTree) -> void:
	var probes := GubbinsProbes.new()
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.probes = probes
	var rules: Array[GubbinsRule] = [
		_rule("TEST-LIVE-001", "frame.mean > 0 and fps > 0", "frame.mean", PackedStringArray(["frame.mean"])),
		_rule("TEST-VERDICT-001", "bound_by.none == 0"),
	]
	diagnosis.rules = rules
	diagnosis.acquire()
	checks.expect(await _raised_within(tree, diagnosis, "TEST-LIVE-001", LIVE_SECONDS),
			"a live rule on the frame's mean raises within its first window")
	checks.expect(await _raised_within(tree, diagnosis, "TEST-VERDICT-001", VERDICT_SECONDS),
			"a live rule on the Bound by verdict raises once the verdict is judged")
	for finding: GubbinsFinding in diagnosis.get_findings():
		if finding.get_rule_id() == "TEST-LIVE-001":
			checks.expect(float(finding.get_evidence().get("frame.mean", 0.0)) > 0.0,
					"its evidence is the window's mean frame")
	diagnosis.release()
	checks.expect(not probes.is_any_on(), "the live diagnosis let go of its probes")


func _check_switched_off(checks: Checks, tree: SceneTree) -> void:
	checks.expect(not GubbinsModules.is_enabled("diagnose"), "Diagnose is switched off")
	var probes := GubbinsProbes.new()
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.probes = probes
	var rules: Array[GubbinsRule] = [_rule("TEST-OFF-001", "frame.mean > 0")]
	diagnosis.rules = rules
	var raised: Array[GubbinsFinding] = []
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void: raised.append(finding))
	var before := Checks.frame_connections(tree)
	checks.expect(not diagnosis.acquire(), "a diagnosis cannot be acquired while Diagnose is off")
	await Checks.frames(tree, 4)
	diagnosis.evaluate(SECOND)
	checks.expect(not diagnosis.is_held(), "it is not held")
	checks.expect(not probes.is_any_on(), "no probe is on while Diagnose is off")
	checks.expect(raised.is_empty(), "no rule raises while Diagnose is off")
	checks.expect_eq(Checks.frame_connections(tree), before, "nothing connects to a frame signal")
