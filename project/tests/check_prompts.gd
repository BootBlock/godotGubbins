## The golden prompts: for each core rule, the prompt built from fixed evidence (its rule raised on scripted figures
## that model its cause, a fixed environment, scene, verdict and bundle name, and a redactor told synthetic facts) must
## equal its committed file, `tests/prompts/<rule id>.md`, character for character. The regressions it catches: any
## change to what a prompt says or how it is laid out (the template, the builder's blocks, the guidance, the number
## formats, the redactor) that was not meant, and reviewed as a change of the golden file; a prompt of a core rule
## that is cut, cut short or over the default cap; and a redaction of the suite's own text (the golden evidence holds
## nothing personal, so any redaction is over-redaction). Of the shipped rewrite templates: one missing, of the wrong
## kind or with a placeholder that does not exist; one that leaves out a part of the advice; one whose own words the
## redactor would take; and one so long that the evidence no longer fits the default cap. For each rewrite target, the
## prompt built from fixed figures and the real source of its advisor scene must equal
## `tests/prompts/rewrite/<target>.md` in the same way.
## Run with `-- --update-golden` to write the golden files afresh, then review their diff.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const CoreRules := preload("res://tests/check_core_rules.gd")
const CheckGuide := preload("res://tests/check_guide.gd")
const Proofs := preload("res://diagnose/proofs.gd")
const GOLDEN := "res://tests/prompts"
const SECOND := 1_000_000
const REWRITE_TEMPLATES := "res://addons/gubbins/prompts/rewrite"
## The rewrite advice's targets, each with its template.
const TARGETS: PackedStringArray = ["do_less_work", "script_fix", "native_cpp", "worker_thread", "compute_shader",
		"vertex_shader", "fragment_shader"]
## What every rewrite's prompt states.
const REWRITE_PLACEHOLDERS: PackedStringArray = ["hot_path", "source_lines", "recommended", "strength", "confidence",
		"steps", "why_not", "gain", "target_costs", "signals", "static_read", "sources", "public_api", "rule_id",
		"verify", "baseline", "cut_notice"]
## The most a rewrite template may write of its own: the rest of the default cap is the evidence's.
const REWRITE_TEXT_MAX := 7000
const REWRITE_GOLDEN := "res://tests/prompts/rewrite"
## Each target's hot path: the scope of the advisor scene of its name, and the figures its scene is there to show.
const HOT_PATHS := {
	"do_less_work": ["props.turn", {"hot.calls": 400.0, "hot.unseen": 90.0, "hot.unchanged": 90.0}],
	"script_fix": ["units.nearest", {"hot.calls": 1.0, "hot.unchanged": 0.0, "hot.elements": 40.0, "hot.scaling": 2.0}],
	"native_cpp": ["foragers.live", {"hot.calls": 1.0, "hot.unchanged": 0.0, "hot.elements": 2000.0}],
	"worker_thread": ["balls.bounce", {"hot.calls": 1.0, "hot.elements": 3000.0, "hot.scaling": 1.0, "proof.worker": 1.0}],
	"compute_shader": ["sparks.fly", {"hot.calls": 1.0, "hot.elements": 12000.0, "hot.scaling": 1.0, "proof.worker": 1.0,
			"proof.compute": 1.0}],
	"vertex_shader": ["reeds.sway", {"hot.calls": 1.0, "hot.elements": 2000.0, "hot.scaling": 1.0, "proof.worker": 1.0,
			"proof.compute": 1.0, "proof.vertex": 1.0}],
	"fragment_shader": ["sign.paint", {"hot.calls": 1.0, "hot.elements": 9216.0, "hot.scaling": 1.0,
			"proof.fragment": 1.0}],
}
const HOT_COST := {"hot.ms": 6.0, "hot.share_of_process": 80.0, "budget.process_ms": 4.0}

## The "Bound by" verdict each rule's finding is raised under.
const VERDICTS := {
	"CPU-SCRIPT-001": "Game logic: 6.0 of 9.0 ms",
	"CPU-NODES-001": "Game logic: 3.0 of 6.0 ms",
	"GPU-COMPILE-001": "Held by VSync at 60 FPS",
	"CPU-DRAWCALLS-001": "CPU rendering: 6.0 of 9.0 ms",
	"GPU-SHADOW-001": "GPU: 16.0 of 16.7 ms",
	"GPU-FILL-001": "GPU: 16.0 of 16.7 ms",
	"GPU-GI-001": "GPU: 16.0 of 16.7 ms",
	"PHYS-JITTER-001": "Waiting: work 3.0 of 6.9 ms",
	"PHYS-COST-001": "Physics: 6.0 of 9.0 ms",
	"MEM-LEAK-001": "Waiting: work 4.0 of 16.7 ms",
	"CPU-LOG-001": "Game logic: 3.0 of 6.0 ms",
	"CPU-LOG-002": "Game logic: 3.0 of 6.0 ms",
	"MEM-GROWTH-001": "Waiting: work 4.0 of 16.7 ms",
	"MEM-PRESSURE-001": "Memory: 0.3 GB available",
	"MEM-COMMIT-001": "Memory: 0.3 GB available",
	"MEM-VIDEO-001": "Video memory 116% full",
}


func run(checks: Checks, _tree: SceneTree) -> void:
	var args := OS.get_cmdline_user_args()
	if args.has("--guide-off") or args.has("--diagnose-off"):
		return
	_check_rewrite_templates(checks)
	var update := args.has("--update-golden")
	var rules := {}
	for rule in CheckGuide._core_rules():
		rules[rule.id] = rule
	var scenes := {}
	for proof: Dictionary in Proofs.PROOFS:
		scenes[proof["fires"][0]] = proof["scene"]
	if not GubbinsModules.is_enabled("benchmark"):
		# The golden prompts say how to save a baseline, which only the benchmark module can.
		return
	var builder := GubbinsPromptBuilder.new()
	builder.redactor = CheckGuide.fixed_redactor()
	builder.max_characters = 12000
	for case: Dictionary in CoreRules.cases():
		var id: String = case["id"]
		if id == "MEM-VIDEO-001" and not GubbinsModules.is_enabled("counters"):
			continue # Its figures have no name and no unit then.
		var finding := _raised(rules[id], case, VERDICTS[id])
		if finding == null:
			checks.fail("%s did not raise for its golden prompt" % id)
			continue
		var evidence := CheckGuide.fixed_evidence(finding)
		var scene: String = scenes.get(id, Proofs.CLEAN)
		evidence.scene_path = scene
		evidence.node_paths = PackedStringArray(["/root/" + scene.get_file().get_basename().to_pascal_case()])
		evidence.evidence_file = "%s-20261218-120000.json" % id
		var prompt := builder.build(evidence)
		var places := PackedStringArray(case.get("places", []))
		checks.expect_eq(evidence.to_dictionary()["finding"]["places"], places, "%s's bundle holds its places" % id)
		for place in places:
			checks.expect(prompt.get_text().contains(place), "%s's prompt names the place %s" % [id, place])
		_check_golden(checks, id, prompt, GOLDEN.path_join(id + ".md"), update)
	if GubbinsModules.is_enabled("advisor"):
		_check_rewrite_prompts(checks, rules["CPU-SCRIPT-001"], update)


## `prompt`, of the case `id`, whole, unredacted and equal to its golden file at `path`; with `update`, writes the file.
static func _check_golden(checks: Checks, id: String, prompt: GubbinsPrompt, path: String, update: bool) -> void:
	checks.expect(prompt.get_cut().is_empty() and not prompt.is_truncated() and
			prompt.get_character_count() <= 12000, "%s's prompt fits the default cap whole (%d characters, cut %s)" %
			[id, prompt.get_character_count(), prompt.get_cut()])
	var redactions := 0
	for count: int in prompt.get_redactions().values():
		redactions += count
	checks.expect_eq(redactions, 0, "%s's prompt redacts nothing of the suite's own text (%s)" %
			[id, prompt.get_redactions()])
	if update:
		DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(path.get_base_dir()))
		var file := FileAccess.open(path, FileAccess.WRITE)
		file.store_string(prompt.get_text())
		file.close()
		print("Wrote ", path)
		return
	var golden := FileAccess.get_file_as_string(path)
	checks.expect(not golden.is_empty(), "%s has its golden prompt, %s" % [id, path])
	checks.expect(prompt.get_text() == golden, "%s's prompt equals its golden file (first difference at %d)" %
			[id, _first_difference(prompt.get_text(), golden)])


## Each target's rewrite prompt, from its own shipped template: the finding raised on a script's cost, the advice on
## fixed figures and the scene's own script, and that script's source and public API.
static func _check_rewrite_prompts(checks: Checks, rule: GubbinsRule, update: bool) -> void:
	var values := CoreRules.CLEAN.duplicate()
	values["process.mean"] = 6.0
	var finding := CheckGuide._finding_of(rule, values, VERDICTS[rule.id])
	var builder := GubbinsRewritePromptBuilder.new()
	builder.redactor = CheckGuide.fixed_redactor()
	builder.max_characters = 12000
	var advisor := GubbinsAdvisor.new()
	for target: String in HOT_PATHS:
		var figures: Dictionary = HOT_PATHS[target][1].merged(HOT_COST)
		var script: GDScript = load("res://advisor/%s/%s.gd" % [target, target])
		var advice := advisor.advise_figures(HOT_PATHS[target][0], figures, script)
		if advice == null or not advice.has_rewrite():
			checks.fail("%s has no advice for its golden prompt" % target)
			continue
		var fixed := CheckGuide.fixed_evidence(finding)
		# The source and the API are read as they are for a real finding; what depends on the machine is fixed.
		var evidence := GubbinsRewriteEvidence.gather_rewrite(finding, advice)
		for field in ["engine", "renderer", "platform", "cpu", "gpu", "memory"]:
			evidence.set(field, fixed.get(field))
		evidence.scene_path = "res://advisor/%s/%s.tscn" % [target, target]
		evidence.node_paths = PackedStringArray(["/root/" + target.to_pascal_case()])
		evidence.evidence_file = "%s-20261218-120000.json" % rule.id
		_check_golden(checks, target, builder.build(evidence), REWRITE_GOLDEN.path_join(target + ".md"), update)


func _check_rewrite_templates(checks: Checks) -> void:
	var redactor := CheckGuide.fixed_redactor()
	for target in TARGETS:
		var path := REWRITE_TEMPLATES.path_join(target + ".tres")
		var template: GubbinsPromptTemplate = null
		if ResourceLoader.exists(path):
			template = load(path) as GubbinsPromptTemplate
		if template == null:
			checks.fail("%s has no template" % target)
			continue
		checks.expect(template.kind == GubbinsPromptTemplate.KIND_REWRITE and template.get_problems().is_empty(),
				"%s's template is a rewrite's with no fault (%s)" % [target, template.get_problems()])
		var own := template.text
		for placeholder in REWRITE_PLACEHOLDERS:
			checks.expect(own.contains("{{%s}}" % placeholder), "%s's template states %s" % [target, placeholder])
			own = own.replace("{{%s}}" % placeholder, "")
		checks.expect(own.length() <= REWRITE_TEXT_MAX, "%s's template leaves room for the evidence (%d characters)" %
				[target, own.length()])
		checks.expect(redactor.redact(own) == own, "the redactor takes nothing of %s's own words" % target)


## The finding of `rule` raised on its case's cause, under `verdict`, or null.
static func _raised(rule: GubbinsRule, case: Dictionary, verdict: String) -> GubbinsFinding:
	var level: Dictionary = case.get("level", {})
	var cause: Callable = case.get("cause", func(_window: int) -> Dictionary: return level)
	var diagnosis := CheckGuide._diagnosis_of([rule] as Array[GubbinsRule], CoreRules.CLEAN)
	diagnosis.metrics.verdict = verdict
	diagnosis.metrics.places = PackedStringArray(case.get("places", []))
	for window in range(1, int(case["raises_at"]) + 1):
		CoreRules._feed(diagnosis, window, cause.call(window))
	return diagnosis.get_findings()[0] if not diagnosis.get_findings().is_empty() else null


static func _first_difference(left: String, right: String) -> int:
	for index in mini(left.length(), right.length()):
		if left[index] != right[index]:
			return index
	return mini(left.length(), right.length())
