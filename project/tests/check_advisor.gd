## The advisor: its classes and settings, the static read, the calibration, the advice on figures, the rewrite prompt
## and the work for a watched finding. The regressions each check catches: a class or a Project Setting not registered,
## or a setting with the wrong default; a shipped rewrite rule that does not load; a script with no source read as an
## empty one; a gain with a number no calibration gave, or a calibration entry with a fault taken in silence; an advice
## that hides that the script profiler is not one of its sources; a path of engine calls given a rewrite, or a prompt; a
## rewrite prompt over its cap, unredacted, or built from other evidence; a public API that misses a member or names a
## private one; a finding of another area worked for; an advisor that never answers, that answers for a scope that did
## not run, that goes on holding a figure or a frame signal once it has answered, or that measures again what stands; a
## path of another script's code given up as the engine's; a compute shader advised for a renderer that cannot run one;
## a scope around another, or a worker's, taken for the hot path; lines counted in the file but cut from the running
## script; a script that the game never loaded, loaded for the advice or taken for the running one; a hot path called not
## worth it whose source was not read; one of two scopes of one name taken for the other, or two ways to begin one scope
## taken for two; a note asked for that the script gives; and the switched-off module,
## which must install and do nothing.
## Run with `-- --advisor-off` (and `gubbins/modules/advisor/enabled=false` in override.cfg) to check the switched-off
## module instead; with `-- --diagnose-off` or `-- --guide-off` the advisor is off too (it needs both).
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Guide := preload("res://tests/check_guide.gd")
const HOT_SCENE := "res://advisor/do_less_work/do_less_work.tscn"
const HOT_SCOPE := &"props.turn"
const HOT_SCRIPT := "res://advisor/do_less_work/do_less_work.gd"
## The script of this check, whose `Nest` is measured, and one that begins a scope of the same name and is never loaded.
const OWN_SCRIPT := "res://tests/check_advisor.gd"
const UNUSED_SCRIPT := "res://tests/advisor_unused.gd"
const ENGINE_SCRIPT := "res://advisor/engine_bound/engine_bound.gd"
const COMPUTE_SCRIPT := "res://advisor/gpu_compute/gpu_compute.gd"
const SECOND := 1_000_000
## The most time the advisor is given to answer: a span to watch, not a timing (it measures for five seconds).
const ANSWER_USEC := 60 * SECOND
const FRAME_RATE := 60
## The renderer the advice is asked for: a headless run draws with none.
const RENDERER := "forward_plus"
## How long the planted scopes of `Nest` sleep, on the main thread and on a worker.
const INNER_USEC := 2000
const WORKER_USEC := 6000
## Each setting the module declares and its default.
var _settings := {
	"gubbins/advisor/areas": PackedStringArray(["cpu", "physics"]),
	"gubbins/advisor/packs": PackedStringArray(),
	"gubbins/advisor/overrides": {},
	"gubbins/advisor/strong_confidence": 0.7,
	"gubbins/advisor/maybe_confidence": 0.4,
	"gubbins/advisor/templates": {},
}


## Marks a frame's draw as the engine does, once every other node has processed: a headless run draws nothing, so
## nothing else tells the sampler where the process step ends.
class Draw extends Node:
	func _init() -> void:
		process_priority = 1000

	func _process(_delta: float) -> void:
		RenderingServer.frame_pre_draw.emit()
		RenderingServer.frame_post_draw.emit()


## A scope that is all another scope's time, and one that takes longer on a worker.
class Nest extends Node:
	var _task := -1

	func _process(_delta: float) -> void:
		_wait()
		_task = WorkerThreadPool.add_task(_work)
		GubbinsScope.begin(&"check.advisor_outer")
		GubbinsScope.begin(&"check.advisor_inner")
		OS.delay_usec(INNER_USEC)
		GubbinsScope.end()
		GubbinsScope.end()

	func _exit_tree() -> void:
		_wait()

	func _wait() -> void:
		if _task >= 0:
			WorkerThreadPool.wait_for_task_completion(_task)
		_task = -1

	func _work() -> void:
		GubbinsScope.begin(&"check.advisor_worker")
		OS.delay_usec(WORKER_USEC)
		GubbinsScope.end()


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
	GubbinsAdvisor.get_shared().renderer = RENDERER
	_check_rules(checks)
	_check_static_read(checks)
	_check_calibration(checks)
	_check_figures(checks)
	_check_unread(checks)
	_check_no_source(checks)
	_check_renderer(checks)
	_check_api(checks)
	_check_prompt(checks)
	if args.has("--capture-off"):
		_check_without_capture(checks)
	else:
		await _check_work(checks, tree)
		await _check_ranking(checks, tree)
	GubbinsAdvisor.get_shared().renderer = ""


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
	advisor.renderer = RENDERER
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


## A loop that calls another script's slow method: no engine call, and nothing that this script can say of its time.
func _check_unread(checks: Checks) -> void:
	var script := GDScript.new()
	script.source_code = "extends RefCounted\n\nvar _enemies: Array[Object] = []\n\n\n" + \
			"func _process(delta: float) -> void:\n" + \
			"\tGubbinsScope.begin(&\"enemies.think\")\n\tfor enemy: Object in _enemies:\n\t\tenemy.think(delta)\n" + \
			"\tGubbinsScope.end()\n"
	var figures := {"hot.ms": 6.0, "hot.calls": 1.0, "hot.elements": 200.0, "budget.process_ms": 4.0}
	var advice := GubbinsAdvisor.get_shared().advise_figures(&"enemies.think", figures, script)
	checks.expect(not advice.has_rewrite() and advice.get_strength() == GubbinsAdvice.STRENGTH_NOT_KNOWN,
			"a path of another script's code is not known, never not worth it (%s)" % advice.get_strength_text())
	checks.expect(advice.get_why().contains("enemy.think (line 9)") and advice.get_why().contains("Put a cost scope"),
			"it says which call was not read, and to put a scope there (%s)" % advice.get_why())
	var marks := advice.get_figures()
	checks.expect(marks["static.unread_calls"] == 1.0 and marks["static.engine_call_share"] == 0.0,
			"the call is counted as unread, and as no engine call (%s)" % marks)
	checks.expect(Array(advice.get_sources()).any(func(line: String) -> bool: return line.begins_with("Not read: ")),
			"its sources say so too (%s)" % advice.get_sources())


## Without a source, or with two scopes of the name in it, nothing says that no change is worth it.
func _check_no_source(checks: Checks) -> void:
	var figures := {"hot.ms": 6.0, "hot.calls": 1.0, "hot.elements": 200.0, "budget.process_ms": 4.0}
	var advisor := GubbinsAdvisor.get_shared()
	var advice := advisor.advise_figures(&"a.path", figures)
	checks.expect(not advice.has_rewrite() and advice.get_strength() == GubbinsAdvice.STRENGTH_NOT_KNOWN and
			advice.get_why().contains("was not read"),
			"a path whose source was not read is not known, never not worth it (%s)" % advice.get_why())
	var script := GDScript.new()
	script.source_code = "extends RefCounted\n\n\nfunc one() -> void:\n\tGubbinsScope.begin(&\"a.path\")\n" + \
			"\tGubbinsScope.end()\n\n\nfunc two() -> void:\n\tGubbinsScope.begin(&\"a.path\")\n\tGubbinsScope.end()\n"
	var either := advisor.advise_figures(&"a.path", figures, script)
	checks.expect(either.get_first_line() == 0 and either.get_strength() == GubbinsAdvice.STRENGTH_NOT_KNOWN and
			Array(either.get_sources()).any(func(line: String) -> bool: return line.contains("at 2 places")),
			"of two scopes of one name neither is read for the other (%s)" % either.get_sources())
	# Two branches that begin one scope, with one end: one place, and one hot path.
	var branches := GDScript.new()
	branches.source_code = "extends RefCounted\n\n\nfunc one(node: Node3D) -> void:\n\tif node != null:\n" + \
			"\t\tGubbinsScope.begin_for(&\"a.path\", node)\n\telse:\n\t\tGubbinsScope.begin(&\"a.path\")\n" + \
			"\tstr(1)\n\tGubbinsScope.end()\n"
	var shared := advisor.advise_figures(&"a.path", figures, branches)
	checks.expect(shared.get_first_line() == 6 and shared.get_last_line() == 10,
			"two ways to begin one scope are one place, which is read (%s)" % shared.get_sources())
	# The object is noted, so only the result is asked for.
	checks.expect(shared.get_strength() == GubbinsAdvice.STRENGTH_NOT_KNOWN and
			shared.get_why().contains("GubbinsScope.end_with") and not shared.get_why().contains("begin_for"),
			"the advice asks only for the notes that the script does not give (%s)" % shared.get_why())


## A renderer with no RenderingDevice cannot run a compute shader.
func _check_renderer(checks: Checks) -> void:
	var advisor := GubbinsAdvisor.new()
	advisor.renderer = "gl_compatibility"
	var figures := {"hot.ms": 6.0, "hot.calls": 1.0, "hot.elements": 65536.0, "budget.process_ms": 4.0}
	var advice := advisor.advise_figures(&"particles.step", figures, load(COMPUTE_SCRIPT))
	checks.expect(advice.has_rewrite() and advice.get_target() != GubbinsRewriteRule.TARGET_GPU_COMPUTE,
			"no compute shader is advised for the Compatibility renderer (%s)" % advice.get_recommended())
	checks.expect(Array(advice.get_why_not()).any(func(line: String) -> bool:
			return line.begins_with("Compute shader: ") and line.contains("RenderingDevice")),
			"and the advice says why (%s)" % advice.get_why_not())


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
	# One character less than the whole prompt, however long its texts are.
	var cap := prompt.get_character_count() - 1
	builder.max_characters = cap
	var small := builder.build(evidence)
	checks.expect(small.get_character_count() <= cap and not small.get_cut().is_empty() and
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
	var draw: Node = null
	if DisplayServer.get_name() == "headless":
		draw = Draw.new()
		tree.root.add_child(draw)
	# A script in use whose file is another text: a line was added above everything since it was loaded.
	var script: GDScript = load(HOT_SCRIPT)
	var file_source := FileAccess.get_file_as_string(HOT_SCRIPT)
	var used_source := script.source_code
	script.source_code = "# One more line.\n" + used_source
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
	script.source_code = used_source
	var advice := advisor.advise(finding)
	if advice != null:
		checks.expect(advice.get_hot_path() == String(HOT_SCOPE) and advice.get_script_path() == HOT_SCRIPT,
				"the hot path is the costliest scope that ran (%s)" % advice.get_place())
		var figures := advice.get_figures()
		checks.expect(figures["hot.ms"] > 0.0 and figures["hot.calls"] == 400.0 and figures["hot.share_of_process"] > 0.0,
				"its figures are measured (%s)" % figures)
		var evidence: GubbinsRewriteEvidence = advisor.gather_evidence(finding)
		checks.expect(evidence != null and evidence.advice == advice and
				evidence.source_lines.strip_edges().begins_with("GubbinsScope.begin_for(&\"props.turn\", prop)"),
				"the evidence of its prompt holds the path's own source, from its first line (%s)" % evidence.source_lines)
		var in_file: int = GubbinsStaticRead.read_text(file_source).get_scopes()[0]["first_line"]
		checks.expect_eq(advice.get_first_line(), in_file + 1, "its lines are the running script's, not the file's")
		checks.expect(Array(advice.get_sources()).any(func(line: String) -> bool:
				return line.contains("differs from its file")), "and it says that the two differ (%s)" %
				advice.get_sources())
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
	if draw != null:
		draw.free()
	Engine.max_fps = max_fps_before
	await Checks.frames(tree, 2)
	checks.expect_eq(Checks.frame_connections(tree), connections, "it leaves no frame signal connected")


## The hot path is the scope that takes the main thread's time itself: neither the one around it, whose time is all its,
## nor a worker's, which takes longer.
func _check_ranking(checks: Checks, tree: SceneTree) -> void:
	var advisor := GubbinsAdvisor.new()
	var max_fps_before := Engine.max_fps
	Engine.max_fps = FRAME_RATE
	var nest := Nest.new()
	tree.root.add_child(nest)
	var diagnosis := _raised(&"cpu")
	advisor.watch(diagnosis)
	var started := Time.get_ticks_usec()
	while advisor.is_working() and Time.get_ticks_usec() - started < ANSWER_USEC:
		await tree.process_frame
	var advice := advisor.advise(diagnosis.get_findings()[0])
	checks.expect(advice != null and advice.get_hot_path() == "check.advisor_inner",
			"the hot path is the scope whose own time on the main thread is the most (%s)" %
			(advice.get_place() if advice != null else advisor.get_reason(diagnosis.get_findings()[0])))
	checks.expect(FileAccess.file_exists(UNUSED_SCRIPT) and not ResourceLoader.has_cached(UNUSED_SCRIPT),
			"no script that the game never loaded is loaded for the advice")
	checks.expect(advice != null and advice.get_script_path() == OWN_SCRIPT, "nor taken for the one that ran (%s)" %
			(advice.get_place() if advice != null else ""))
	advisor.unwatch(diagnosis)
	nest.free()
	Engine.max_fps = max_fps_before
	await Checks.frames(tree, 2)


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
