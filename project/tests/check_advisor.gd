## The advisor: its classes and settings, the static read, the calibration, the advice on figures, the rewrite prompt and
## the work for a watched finding. The regressions each check catches: a class or a Project Setting not registered, or a
## setting with the wrong default; a shipped rewrite rule that does not load; a script with no source read as an empty one;
## a gain with a number no calibration gave, or a calibration entry with a fault taken in silence; an advice that hides
## that the script profiler is not one of its sources; a path of engine calls given a rewrite, or a prompt; a rewrite
## prompt over its cap, unredacted, or built from other evidence; a public API that misses a member or names a private one;
## a finding of another area worked for; an advisor that never answers, that answers for a scope that did not run, that
## goes on holding a figure or a frame signal once it has answered, or that measures again what stands; and the
## switched-off module, which must install and do nothing.
## Run with `-- --advisor-off` (and `gubbins/modules/advisor/enabled=false` in override.cfg) to check the switched-off
## module instead; with `-- --diagnose-off` or `-- --guide-off` the advisor is off too (it needs both).
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Guide := preload("res://tests/check_guide.gd")
const HOT_SCENE := "res://advisor/do_less_work/do_less_work.tscn"
const HOT_SCOPE := &"props.turn"
const HOT_SCRIPT := "res://advisor/do_less_work/do_less_work.gd"
const ENGINE_SCRIPT := "res://advisor/engine_bound/engine_bound.gd"
const COMPUTE_SCRIPT := "res://advisor/gpu_compute/gpu_compute.gd"
const SECOND := 1_000_000
## The most time the advisor is given to answer: a span to watch, not a timing (it measures for five seconds).
const ANSWER_USEC := 60 * SECOND
const FRAME_RATE := 60
## Each setting the module declares and its default.
var _settings := {
	"gubbins/advisor/areas": PackedStringArray(["cpu", "physics"]),
	"gubbins/advisor/packs": PackedStringArray(),
	"gubbins/advisor/overrides": {},
	"gubbins/advisor/strong_confidence": 0.7,
	"gubbins/advisor/maybe_confidence": 0.4,
	"gubbins/advisor/templates": {},
}


func run(checks: Checks, tree: SceneTree) -> void:
	var args := OS.get_cmdline_user_args()
	for setting: String in _settings:
		checks.expect(ProjectSettings.has_setting(setting), "%s is declared" % setting)
	if args.has("--advisor-off") or args.has("--guide-off") or args.has("--diagnose-off"):
		await _check_switched_off(checks, tree, not args.has("--diagnose-off"))
		return
	checks.expect(GubbinsModules.is_enabled("advisor"), "the advisor runs by default")
	for setting: String in _settings:
		checks.expect_eq(ProjectSettings.get_setting(setting), _settings[setting], "%s defaults as documented" % setting)
	_check_rules(checks)
	_check_static_read(checks)
	_check_calibration(checks)
	_check_figures(checks)
	_check_api(checks)
	_check_prompt(checks)
	if args.has("--capture-off"):
		_check_without_capture(checks)
	else:
		await _check_work(checks, tree)


## A diagnosis over scripted metrics whose one rule, of the area `area`, has raised its finding.
static func _raised(area: StringName) -> GubbinsDiagnosis:
	var rule := GubbinsRule.new()
	rule.id = "TEST-ADVISE-001"
	rule.title = &"A step takes longer than its budget"
	rule.area = area
	rule.trigger = "process.mean > budget.process_ms"
	rule.evidence = PackedStringArray(["process.mean"])
	var rules: Array[GubbinsRule] = [rule]
	var metrics := GubbinsScriptedMetrics.new()
	metrics.values = {"process.mean": 6.0, "budget.process_ms": 4.0}
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.metrics = metrics
	diagnosis.rules = rules
	diagnosis.evaluate(SECOND)
	return diagnosis


## The advice on the hot path of `scope` in the script at `path`, six milliseconds a frame over `elements` elements.
static func _advice(scope: StringName, path: String, elements: float) -> GubbinsAdvice:
	return GubbinsAdvisor.get_shared().advise_figures(scope, {"hot.ms": 6.0, "hot.calls": 1.0,
			"hot.elements": elements, "budget.process_ms": 4.0}, load(path))


func _check_rules(checks: Checks) -> void:
	for name in ["GubbinsAdvisor", "GubbinsAdvice", "GubbinsStaticRead", "GubbinsRewriteRule", "GubbinsRewriteBlocker",
			"GubbinsCalibration", "GubbinsRewriteEvidence", "GubbinsRewritePromptBuilder"]:
		checks.expect(ClassDB.class_exists(name), "%s is registered" % name)
	var advisor := GubbinsAdvisor.get_shared()
	checks.expect(advisor != null, "the shared advisor exists while the module runs")
	checks.expect(advisor.get_problems().is_empty(), "the core rewrite rules load with no fault (%s)" %
			advisor.get_problems())
	checks.expect_eq(advisor.get_rule_ids().size(), 14, "each rule of the core pack is loaded")

	# Its own rules, one of them faulty, in place of the packs.
	var good := GubbinsRewriteRule.new()
	good.id = "TEST-GOOD"
	good.title = &"A shader"
	good.target = GubbinsRewriteRule.TARGET_GPU_VERTEX
	good.when = "hot.ms > 1"
	good.confidence = "0.5"
	good.why = "It takes {hot.ms}."
	var bad: GubbinsRewriteRule = good.duplicate()
	bad.id = "TEST-BAD"
	bad.when = "hot.ms > 1 for 2s"
	var own := GubbinsAdvisor.new()
	own.rules = [good, bad] as Array[GubbinsRewriteRule]
	checks.expect_eq(own.get_rule_ids(), PackedStringArray(["TEST-GOOD"]), "a faulty rule is left out alone")
	checks.expect(own.get_problems().size() == 1 and own.get_problems()[0].begins_with("TEST-BAD: when, column "),
			"its fault is named by its id, its field and its column (%s)" % own.get_problems())
	var advice := own.advise_figures(&"a.path", {"hot.ms": 2.0})
	checks.expect(advice.get_target() == GubbinsRewriteRule.TARGET_GPU_VERTEX and
			advice.get_strength() == GubbinsAdvice.STRENGTH_MAYBE and advice.get_why() == "It takes 2.00 ms.",
			"the advice is by its own rules, with their figures filled in (%s)" % advice.get_why())
	checks.expect(advice.get_first_line() == 0 and advice.get_last_line() == 0 and advice.get_place() == "a.path",
			"a hot path whose source is not known is given no lines (%s)" % advice.get_place())


func _check_static_read(checks: Checks) -> void:
	var read := GubbinsStaticRead.read(load(HOT_SCRIPT))
	checks.expect(read.get_reason() == GubbinsStaticRead.REASON_NONE and read.is_complete(), "a script's source is read")
	var scopes := read.get_scopes()
	checks.expect(scopes.size() == 1 and scopes[0]["name"] == String(HOT_SCOPE) and scopes[0]["function"] == "_process",
			"its cost scope is found (%s)" % [scopes])
	var marks := read.get_marks(scopes[0]["first_line"], scopes[0]["last_line"])
	checks.expect_eq(marks.get("static.node_per_element"), 1.0, "its marks are counted, by their ids")
	checks.expect_eq(GubbinsStaticRead.read(null).get_reason(), GubbinsStaticRead.REASON_NOT_GDSCRIPT,
			"no script gives no reading")
	# What an exported game's script is: one with no source.
	var compiled := GubbinsStaticRead.read(GDScript.new())
	checks.expect(compiled.get_reason() == GubbinsStaticRead.REASON_SOURCE_UNAVAILABLE and not compiled.is_complete() and
			compiled.get_marks(1, 10).is_empty(), "a script with no source is said to have none, and is given no marks")


func _check_calibration(checks: Checks) -> void:
	var shipped := GubbinsCalibration.shipped()
	checks.expect(shipped != null and shipped.entries.is_empty(), "the shipped calibration claims nothing")
	var entry := {"shape": "per_element_motion", "target": "gpu_compute", "platform": OS.get_name().to_lower(),
			"low": 2.0, "high": 3.0, "engine": "4.8", "measured_on": "2026-12-21", "method": "a made-up entry"}
	var faulty := entry.duplicate()
	faulty["low"] = "fast"
	var calibration := GubbinsCalibration.new()
	calibration.entries = [faulty, entry] as Array[Dictionary]
	checks.expect(calibration.get_problems().size() == 1 and calibration.get_problems()[0].begins_with("entry 1: "),
			"an entry with a fault is reported by its place (%s)" % calibration.get_problems())
	var advisor := GubbinsAdvisor.new()
	advisor.calibration = calibration
	var figures := {"hot.ms": 6.0, "hot.calls": 1.0, "hot.elements": 65536.0}
	var advice := advisor.advise_figures(&"particles.step", figures, load(COMPUTE_SCRIPT))
	checks.expect_eq(advice.get_gain(), "3.00 ms to 4.00 ms a frame, by the calibration of per_element_motion.",
			"the gain is worked out from the entry of this platform")
	checks.expect(Array(advice.get_sources()).any(func(line: String) -> bool: return line.contains("a made-up entry")),
			"the advice says how the gain was measured")


func _check_figures(checks: Checks) -> void:
	var digits := RegEx.create_from_string("\\d")
	var advice := _advice(&"particles.step", COMPUTE_SCRIPT, 65536.0)
	checks.expect(advice.get_target() == GubbinsRewriteRule.TARGET_GPU_COMPUTE and advice.has_rewrite(),
			"fed figures and a script's marks give an advice (%s)" % advice.get_recommended())
	checks.expect(advice.get_script_path() == COMPUTE_SCRIPT and advice.get_first_line() > 0 and
			advice.get_last_line() > advice.get_first_line(), "it says where the hot path is (%s)" % advice.get_place())
	checks.expect(advice.get_gain().begins_with("Not yet measured") and digits.search(advice.get_gain()) == null,
			"with no calibration the gain is not yet measured, and no number is given (%s)" % advice.get_gain())
	checks.expect_eq(advice.get_why_not().size(), 3, "each other port says why it was not chosen")
	var figures := advice.get_figures()
	checks.expect(figures["hot.elements"] == 65536.0 and figures["static.instance_writes"] == 1.0 and
			is_nan(figures["hot.unseen"]), "it holds the figures it rests on, one not given not measured")

	var engine := _advice(&"bodies.sync", ENGINE_SCRIPT, 256.0)
	checks.expect(not engine.has_rewrite() and engine.get_target() == GubbinsAdvice.NO_TARGET and
			engine.get_strength() == GubbinsAdvice.STRENGTH_NOT_WORTH_IT and engine.get_steps().is_empty(),
			"a path of engine calls is not worth a rewrite (%s)" % engine.get_why())
	for each: GubbinsAdvice in [advice, engine]:
		checks.expect(Array(each.get_sources()).any(func(line: String) -> bool:
				return line.contains("script profiler is not reachable from an editor plugin in Godot 4.8")),
				"an advice says that the script profiler is no source of it (%s)" % each.get_sources())


func _check_api(checks: Checks) -> void:
	var script := GDScript.new()
	script.source_code = "extends RefCounted\n\nsignal spent(amount: int)\n\n@export var speed := 1.5\nvar _hidden := 0\n" + \
			"\n\nfunc spend(amount: int, name) -> bool:\n\tspent.emit(amount)\n\treturn name != null\n" + \
			"\n\nfunc stop() -> void:\n\t_quiet()\n\n\nfunc _quiet() -> void:\n\t_hidden += 1\n"
	checks.expect_eq(script.reload(), OK, "the script of the API check compiles")
	checks.expect_eq(GubbinsRewriteEvidence.api_of(script), PackedStringArray(["signal spent(amount: int)",
			"@export var speed: float", "func spend(amount: int, name: Variant) -> bool", "func stop() -> void"]),
			"the public API is the signals, properties and methods with no private one")


## Evidence of a rewrite with fixed facts: the finding of `diagnosis`, and `advice`.
static func _evidence(diagnosis: GubbinsDiagnosis, advice: GubbinsAdvice) -> GubbinsRewriteEvidence:
	var fixed := Guide.fixed_evidence(diagnosis.get_findings()[0])
	var evidence := GubbinsRewriteEvidence.new()
	for field in ["finding", "engine", "renderer", "platform", "cpu", "gpu", "memory"]:
		evidence.set(field, fixed.get(field))
	evidence.advice = advice
	evidence.source_lines = "GubbinsScope.begin(&\"particles.step\")\n# written by zorbled\nGubbinsScope.end()\n"
	evidence.public_api = PackedStringArray(["func stop() -> void"])
	return evidence


func _check_prompt(checks: Checks) -> void:
	var diagnosis := _raised(&"cpu")
	var advice := _advice(&"particles.step", COMPUTE_SCRIPT, 65536.0)
	var evidence := _evidence(diagnosis, advice)
	var template := GubbinsPromptTemplate.new()
	template.kind = GubbinsPromptTemplate.KIND_REWRITE
	template.text = "# {{recommended}} for {{rule_id}}\n\n{{cut_notice}}\n\n{{hot_path}}, {{strength}}, {{confidence}}\n\n" + \
			"{{source_lines}}\n\n{{steps}}\n\n{{why_not}}\n\n{{gain}}\n\n{{target_costs}}\n\n{{signals}}\n\n" + \
			"{{static_read}}\n\n{{sources}}\n\n{{public_api}}\n"
	template.cut_order = PackedStringArray(["sources", "static_read", "target_costs", "signals", "why_not"])
	checks.expect(template.get_problems().is_empty(), "the inline template has no fault")
	var builder := GubbinsRewritePromptBuilder.new()
	builder.prompt_template = template
	builder.redactor = Guide.fixed_redactor()
	var prompt := builder.build(evidence)
	checks.expect(prompt != null, "a rewrite prompt is built")
	if prompt == null:
		return
	var text := prompt.get_text()
	for part in ["# Compute shader. ", "TEST-ADVISE-001", "`hot.elements` | 65,536 |", "`static.instance_writes` | 1 |",
			"func stop() -> void", "Trade-off:", "- C++ in a GDExtension: ", "Not yet measured", "script profiler", "strong, "]:
		checks.expect(text.contains(part), "the rewrite prompt holds '%s'" % part)
	checks.expect(not text.contains("zorbled") and text.contains("# written by <user>") and
			prompt.get_redactions()["user_name"] == 1, "it is redacted, its source lines too")
	checks.expect(prompt.get_cut().is_empty(), "nothing is cut under the default cap")
	builder.max_characters = 2500
	var small := builder.build(evidence)
	checks.expect(small.get_character_count() <= 2500 and not small.get_cut().is_empty() and
			small.get_cut()[0] == "sources", "it keeps to its cap, cut in the template's order (%s)" % small.get_cut())

	checks.expect(builder.build(Guide.fixed_evidence(diagnosis.get_findings()[0])) == null,
			"no rewrite prompt is built from evidence with no advice")
	checks.expect(builder.build(_evidence(diagnosis, _advice(&"bodies.sync", ENGINE_SCRIPT, 256.0))) == null,
			"no rewrite prompt is built where nothing is worth a rewrite")
	var bundle := evidence.to_dictionary()
	checks.expect(bundle["advice"]["target"] == "gpu_compute" and bundle["advice"]["figures"]["hot.unseen"] == null and
			bundle["rule"]["id"] == "TEST-ADVISE-001", "the evidence bundle holds the advice with the finding")


## With Capture off nothing can be measured, and the advice says so at once.
func _check_without_capture(checks: Checks) -> void:
	var advisor := GubbinsAdvisor.new()
	var diagnosis := _raised(&"cpu")
	advisor.watch(diagnosis)
	var finding: GubbinsFinding = diagnosis.get_findings()[0]
	checks.expect(advisor.get_state(finding) == GubbinsAdvisor.STATE_UNKNOWN and
			advisor.get_reason(finding).contains("capture") and not advisor.is_working(),
			"with Capture off the advisor says that it cannot measure (%s)" % advisor.get_reason(finding))
	advisor.unwatch(diagnosis)


## The work for a watched finding, live: the scripts read, the scopes measured, the advice given and everything let go.
func _check_work(checks: Checks, tree: SceneTree) -> void:
	var advisor := GubbinsAdvisor.new()
	var changed: Array[GubbinsFinding] = []
	advisor.advice_changed.connect(func(finding: GubbinsFinding) -> void: changed.append(finding))
	var connections := Checks.frame_connections(tree)
	var sampler_before := GubbinsProbes.get_shared().is_sampler_on()

	var other := _raised(&"gpu")
	advisor.watch(other)
	checks.expect(advisor.get_state(other.get_findings()[0]) == GubbinsAdvisor.STATE_NONE and not advisor.is_working() and
			Checks.frame_connections(tree) == connections, "a finding of an area it does not advise on starts no work")
	advisor.unwatch(other)

	var max_fps_before := Engine.max_fps
	Engine.max_fps = FRAME_RATE
	var scene: Node = load(HOT_SCENE).instantiate()
	tree.root.add_child(scene)
	var diagnosis := _raised(&"cpu")
	var finding: GubbinsFinding = diagnosis.get_findings()[0]
	advisor.watch(diagnosis)
	checks.expect(advisor.get_state(finding) == GubbinsAdvisor.STATE_GATHERING and advisor.is_working() and
			changed == [finding], "a watched finding is worked for, and the watcher is told")
	var started := Time.get_ticks_usec()
	while advisor.is_working() and Time.get_ticks_usec() - started < ANSWER_USEC:
		await tree.process_frame
	checks.expect_eq(advisor.get_state(finding), GubbinsAdvisor.STATE_READY, "the advice is ready (%s)" %
			advisor.get_reason(finding))
	checks.expect(changed.size() == 2, "the watcher is told of the answer, once")
	var advice := advisor.advise(finding)
	if advice != null:
		checks.expect(advice.get_hot_path() == String(HOT_SCOPE) and advice.get_script_path() == HOT_SCRIPT,
				"the hot path is the costliest scope that ran (%s)" % advice.get_place())
		var figures := advice.get_figures()
		checks.expect(figures["hot.ms"] > 0.0 and figures["hot.calls"] == 400.0 and figures["hot.share_of_process"] > 0.0,
				"its figures are measured (%s)" % figures)
		var evidence: GubbinsRewriteEvidence = advisor.gather_evidence(finding)
		checks.expect(evidence != null and evidence.advice == advice and
				evidence.source_lines.contains("GubbinsScope.begin_for(&\"props.turn\", prop)"),
				"the evidence of its prompt holds the path's own source")
	checks.expect(not GubbinsScope.is_recording(), "once it has answered it holds no scope's recording")
	checks.expect_eq(GubbinsProbes.get_shared().is_sampler_on(), sampler_before, "nor the sampler")

	# Hidden and shown again, a view measures nothing twice.
	advisor.unwatch(diagnosis)
	checks.expect_eq(advisor.get_state(finding), GubbinsAdvisor.STATE_NONE, "it answers nothing for what is not watched")
	advisor.watch(diagnosis)
	checks.expect(advisor.get_state(finding) == GubbinsAdvisor.STATE_READY and not advisor.is_working(),
			"advice that still stands is not worked out again")
	diagnosis.metrics.set_value("process.mean", 1.0)
	diagnosis.evaluate(2 * SECOND)
	checks.expect(finding.is_resolved() and advisor.get_state(finding) == GubbinsAdvisor.STATE_NONE,
			"a finding that resolves has no advice")

	# Raised while watched, then let go in the middle of the work.
	diagnosis.metrics.set_value("process.mean", 6.0)
	diagnosis.evaluate(3 * SECOND)
	checks.expect(advisor.is_working(), "a finding raised while its diagnosis is watched is worked for")
	await Checks.frames(tree, 5)
	advisor.unwatch(diagnosis)
	checks.expect(not advisor.is_working() and not GubbinsScope.is_recording(), "let go in the middle, it stops at once")

	tree.root.remove_child(scene)
	scene.free()
	Engine.max_fps = max_fps_before
	await Checks.frames(tree, 2)
	checks.expect_eq(Checks.frame_connections(tree), connections, "it leaves no frame signal connected")


## With the advisor off (or Guide or Diagnose, which it needs), nothing of it works: no shared advisor, no advice, no
## prompt, and a watch that starts nothing.
func _check_switched_off(checks: Checks, tree: SceneTree, diagnose_runs: bool) -> void:
	checks.expect(not GubbinsModules.is_enabled("advisor"), "the advisor is switched off")
	checks.expect(GubbinsAdvisor.get_shared() == null, "no shared advisor is made, so none is installed")
	var advisor := GubbinsAdvisor.new()
	checks.expect(advisor.advise_figures(&"a.path", {"hot.ms": 6.0}) == null, "it gives no advice on figures")
	checks.expect(advisor.get_rule_ids().is_empty(), "it reads no rule")
	checks.expect(GubbinsRewritePromptBuilder.new().build(GubbinsRewriteEvidence.new()) == null,
			"no rewrite prompt is built")
	if not diagnose_runs:
		return
	var connections := Checks.frame_connections(tree)
	var diagnosis := _raised(&"cpu")
	var finding: GubbinsFinding = diagnosis.get_findings()[0]
	advisor.watch(diagnosis)
	await Checks.frames(tree, 2)
	checks.expect(advisor.get_state(finding) == GubbinsAdvisor.STATE_NONE and not advisor.is_working() and
			diagnosis.finding_raised.get_connections().is_empty() and Checks.frame_connections(tree) == connections,
			"a watch starts nothing while the advisor is off")
	advisor.unwatch(diagnosis)
