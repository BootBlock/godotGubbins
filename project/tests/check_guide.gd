## Guide: guidance, verified findings, the redactor, prompts and evidence bundles. The regressions each check catches:
## a class or a Project Setting not registered, or a setting with the wrong default; a core rule or a rewrite rule
## whose guidance does not resolve, a guidance no rule names, or one that lacks a part (meaning, causes, first checks,
## fixes with trade-offs, links to Godot's documentation, a verify clause), or whose verify clause does not compile
## over the metrics; a guidance pack not read in order, a project guidance that does not replace the shipped one of its
## id in its place, or a missing folder or a file that is not a guidance passing in silence; a rule naming no guidance,
## or a faulty verify clause, not reported (or failing the rule); a resolved finding never verified, verified before
## its clause has held, or verified after its rule was raised again, and a core rule whose fix is never verified once
## its cause goes; a guidebook changed under a diagnosis that keeps its old clauses; the redactor's binding, its counts
## by kind, and the paths and the system's host name it is told for this game; a prompt over its cap, with a cut it
## does not name, with a character count or token estimate that is not its own, or with a name the redactor should have
## taken, or cut labels left untranslated; a template fault not reported, or a finding's template that takes a
## rewrite's placeholder; an evidence bundle not written to its folder by its file name, written unredacted, or not
## announced (waited for or not); and the switched-off module, which must do nothing.
## Run with `-- --guide-off` (and `gubbins/modules/guide/enabled=false` in override.cfg) to check the switched-off
## module instead; with `-- --diagnose-off`, Guide is off too (it needs Diagnose).
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const CoreRules := preload("res://tests/check_core_rules.gd")
const CORE_PACK := "res://addons/gubbins/rules/core"
const REWRITE_PACK := "res://addons/gubbins/advisor/rules/core"
const PACK := "res://tests/guidance"
const PACKS_SETTING := "gubbins/guidance/packs"
const MAX_SETTING := "gubbins/prompt/max_characters"
const SECOND := 1_000_000
## The most frames a bundle written on the worker threads is given to be announced: a span to watch, not a timing.
const ANNOUNCE_FRAMES := 600
const DOCS := "https://docs.godotengine.org/en/stable/"
## The environment variables the redactor for this game also reads a host name from.
const HOST_VARIABLES: PackedStringArray = ["COMPUTERNAME", "HOSTNAME", "HOST"]
## Each setting the module declares and its default.
var _settings := {
	"gubbins/guidance/packs": PackedStringArray(),
	"gubbins/prompt/max_characters": 12000,
	"gubbins/prompt/preview": true,
	"gubbins/prompt/template": "",
}
const KINDS := ["project_path", "user_path", "outside_path", "user_name", "host_name", "email", "ip_address", "token"]


## A host that translates the label of the documentation links and keeps every other key.
class LabelHost extends GubbinsHost:
	const LINKS := "liens de documentation"

	func _translate(key: StringName) -> String:
		return LINKS if key == &"documentation links" else String(key)


func run(checks: Checks, tree: SceneTree) -> void:
	var args := OS.get_cmdline_user_args()
	for setting: String in _settings:
		checks.expect(ProjectSettings.has_setting(setting), "%s is declared" % setting)
	if args.has("--guide-off") or args.has("--diagnose-off"):
		await _check_switched_off(checks, tree, not args.has("--diagnose-off"))
		return
	checks.expect(GubbinsModules.is_enabled("guide"), "Guide runs by default")
	for setting: String in _settings:
		checks.expect_eq(ProjectSettings.get_setting(setting), _settings[setting], "%s defaults as documented" % setting)
	_check_core_guidance(checks)
	_check_pack(checks)
	_check_verified(checks)
	_check_core_verified(checks)
	_check_guidance_faults(checks)
	_check_redactor(checks)
	_check_prompt(checks)
	_check_template(checks)
	await _check_evidence(checks, tree)


## A rule of `id` that fires on `trigger` and names the guidance `guidance_id`.
static func _rule(id: String, trigger: String, guidance_id: StringName) -> GubbinsRule:
	var rule := GubbinsRule.new()
	rule.id = id
	rule.title = StringName(id)
	rule.trigger = trigger
	rule.guidance_id = guidance_id
	return rule


static func _guidance(id: StringName, verify: String) -> GubbinsGuidance:
	var guidance := GubbinsGuidance.new()
	guidance.id = id
	guidance.title = String(id)
	guidance.verify = verify
	return guidance


## A guidebook of `guidance` alone.
static func _guidebook(guidance: Array[GubbinsGuidance]) -> GubbinsGuidebook:
	var guidebook := GubbinsGuidebook.new()
	guidebook.guidance = guidance
	return guidebook


## A diagnosis of `rules` over scripted `values`, its verify clauses from `guidebook` (null: the shared one).
static func _diagnosis_of(rules: Array[GubbinsRule], values: Dictionary,
		guidebook: GubbinsGuidebook = null) -> GubbinsDiagnosis:
	var diagnosis := GubbinsDiagnosis.new()
	var metrics := GubbinsScriptedMetrics.new()
	metrics.values = values
	diagnosis.metrics = metrics
	diagnosis.rules = rules
	diagnosis.verify_source = guidebook
	return diagnosis


## The core pack's rules, each made to apply anywhere (the filters have checks of their own).
static func _core_rules() -> Array[GubbinsRule]:
	var rules: Array[GubbinsRule] = []
	var files := ResourceLoader.list_directory(CORE_PACK)
	files.sort()
	for file in files:
		var rule: GubbinsRule = (load(CORE_PACK.path_join(file)) as GubbinsRule).duplicate()
		rule.renderers = PackedStringArray()
		rule.platforms = PackedStringArray()
		rules.append(rule)
	return rules


## The guidance id of each rule of the shipped rewrite pack, each once.
static func _rewrite_guidance_ids() -> PackedStringArray:
	var ids := PackedStringArray()
	for file in ResourceLoader.list_directory(REWRITE_PACK):
		var id := String(load(REWRITE_PACK.path_join(file)).get("guidance_id"))
		if not ids.has(id):
			ids.append(id)
	return ids


## Whether `guidance` says what a finding means, its causes, checks and fixes, and where to read more.
static func _is_whole(guidance: GubbinsGuidance) -> bool:
	return not guidance.title.is_empty() and not guidance.meaning.is_empty() and guidance.causes.size() >= 3 and \
			guidance.first_checks.size() >= 3 and guidance.fixes.size() >= 3 and guidance.links.size() >= 3


func _check_core_guidance(checks: Checks) -> void:
	var guidebook := GubbinsGuidebook.get_shared()
	checks.expect(guidebook != null, "the shared guidebook exists while Guide runs")
	if guidebook == null:
		return
	checks.expect(guidebook.get_problems().is_empty(), "the core guidance loads with no fault (%s)" %
			guidebook.get_problems())
	var rules := _core_rules()
	# Each rule of either kind has its guidance, and no guidance is without a rule.
	var named := _rewrite_guidance_ids()
	for rule in rules:
		var guidance := guidebook.get_guidance(rule.guidance_id)
		checks.expect(guidance != null and not guidance.verify.is_empty(),
				"%s's guidance %s resolves, and says how its fix is verified" % [rule.id, rule.guidance_id])
		if not named.has(rule.guidance_id):
			named.append(rule.guidance_id)
	named.sort()
	var held := guidebook.get_ids()
	held.sort()
	checks.expect_eq(held, named, "the core guidance is that which the rules and the rewrite rules name")
	for id in held:
		var guidance := guidebook.get_guidance(id)
		checks.expect(_is_whole(guidance), "%s has every part" % guidance.id)
		var texts := guidance.causes + guidance.first_checks + PackedStringArray([guidance.title, guidance.meaning])
		for fix: GubbinsGuidanceFix in guidance.fixes:
			texts.append_array([fix.action, fix.trade_off])
		checks.expect(not "".join(texts).contains("`"), "%s has no Markdown, which the findings view shows as it is" % id)
		for fix: GubbinsGuidanceFix in guidance.fixes:
			checks.expect(not fix.action.is_empty() and not fix.trade_off.is_empty(),
					"each of %s's fixes states its trade-off" % guidance.id)
		for link: GubbinsGuidanceLink in guidance.links:
			checks.expect(link.url.begins_with(DOCS) and not link.title.is_empty(),
					"%s links Godot's documentation (%s)" % [guidance.id, link.url])
	# Every verify clause compiles over the metrics the rules read, with the rules.
	var diagnosis := _diagnosis_of(rules, CoreRules.CLEAN)
	checks.expect_eq(diagnosis.get_rule_ids().size(), rules.size(), "every core rule loads with its guidance")
	checks.expect(diagnosis.get_problems().is_empty(), "every core verify clause compiles (%s)" %
			diagnosis.get_problems())


func _check_pack(checks: Checks) -> void:
	var before: Variant = ProjectSettings.get_setting(PACKS_SETTING)
	ProjectSettings.set_setting(PACKS_SETTING, PackedStringArray([PACK, "res://tests/no_such_guidance"]))
	var guidebook := GubbinsGuidebook.new()
	var ids := guidebook.get_ids()
	var core := GubbinsGuidebook.get_shared().get_ids()
	var expected := core.duplicate()
	expected.append("guide.test.extra")
	checks.expect_eq(ids, expected, "a project pack's guidance replaces the shipped one of its id in its place, and " +
			"a new id follows the core pack's")
	var replaced := guidebook.get_guidance(&"guide.cpu.script")
	checks.expect(replaced != null and replaced.title == "The project's own guidance for a script-heavy frame",
			"the later guidance of an id is the one kept")
	var problems := guidebook.get_problems()
	checks.expect(problems.has("res://tests/guidance/c_not_guidance.tres: pack: the file is not a GubbinsGuidance"),
			"a file in a pack that is not a guidance is reported (%s)" % problems)
	checks.expect(problems.has("res://tests/no_such_guidance: pack: the pack folder does not exist"),
			"a guidance pack folder that does not exist is reported")
	checks.expect_eq(problems.size(), 2, "nothing else is reported")
	ProjectSettings.set_setting(PACKS_SETTING, before)


func _check_verified(checks: Checks) -> void:
	var guidebook := _guidebook([_guidance(&"guide.test.verify", "gpu < budget.gpu_ms * 0.9 for 2s")])
	var rules: Array[GubbinsRule] = [_rule("TEST-VERIFY-001", "gpu > budget.gpu_ms", &"guide.test.verify")]
	var diagnosis := _diagnosis_of(rules, {"gpu": 15.0, "budget.gpu_ms": 10.0}, guidebook)
	checks.expect(diagnosis.get_problems().is_empty(), "a rule with its guidance loads (%s)" % diagnosis.get_problems())
	var raised: Array[GubbinsFinding] = []
	var verified: Array[GubbinsFinding] = []
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void: raised.append(finding))
	diagnosis.finding_verified.connect(func(finding: GubbinsFinding) -> void: verified.append(finding))
	diagnosis.evaluate(SECOND)
	checks.expect_eq(raised.size(), 1, "the rule raises")
	diagnosis.metrics.set_value("gpu", 8.0)
	diagnosis.evaluate(2 * SECOND)
	var finding: GubbinsFinding = raised[0] if not raised.is_empty() else null
	checks.expect(finding != null and finding.is_resolved() and not finding.is_verified(),
			"a finding resolved is not yet verified")
	checks.expect(diagnosis.get_verifying().size() == 1 and diagnosis.get_verifying()[0] == finding,
			"the resolved finding is watched")
	diagnosis.evaluate(3 * SECOND)
	checks.expect(verified.is_empty(), "it is not verified before its clause has held for its 2 s")
	diagnosis.evaluate(4 * SECOND)
	checks.expect(verified.size() == 1 and verified[0] == finding and finding.is_verified() and
			finding.get_verified_usec() == 4 * SECOND, "it is verified once its clause has held for its 2 s")
	checks.expect(diagnosis.get_verifying().is_empty(), "a verified finding is no longer watched")

	# Raised again before it is verified, the old finding never is.
	diagnosis.metrics.set_value("gpu", 15.0)
	diagnosis.evaluate(5 * SECOND)
	diagnosis.metrics.set_value("gpu", 8.0)
	diagnosis.evaluate(6 * SECOND)
	var second: GubbinsFinding = raised[1] if raised.size() > 1 else null
	diagnosis.metrics.set_value("gpu", 15.0)
	diagnosis.evaluate(7 * SECOND)
	diagnosis.metrics.set_value("gpu", 8.0)
	for window in range(8, 12):
		diagnosis.evaluate(window * SECOND)
	checks.expect(second != null and not second.is_verified() and verified.size() == 2 and verified[1] == raised[2],
			"a finding raised again before its fix was verified is never verified; the new one is")

	# A guidebook changed under the diagnosis gives it its new clauses.
	guidebook.guidance = [_guidance(&"guide.test.verify", "gpus < 1")] as Array[GubbinsGuidance]
	checks.expect(diagnosis.get_problems().has("guide.test.verify: verify, column 1: unknown metric 'gpus'"),
			"a diagnosis compiles a changed guidebook's clauses again (%s)" % diagnosis.get_problems())


## Each core rule, its cause fed until it raises and then gone, is verified by its guidance's clause: through the
## shared guidebook, which the guide module installs for every diagnosis.
func _check_core_verified(checks: Checks) -> void:
	var rules := {}
	for rule in _core_rules():
		rules[rule.id] = rule
	for case: Dictionary in CoreRules.cases():
		var id: String = case["id"]
		var level: Dictionary = case.get("level", {})
		var cause: Callable = case.get("cause", func(_window: int) -> Dictionary: return level)
		var after: Callable = case.get("after", func(_window: int) -> Dictionary: return {})
		var diagnosis := _diagnosis_of([rules[id]] as Array[GubbinsRule], CoreRules.CLEAN)
		var verified: Array[GubbinsFinding] = []
		diagnosis.finding_verified.connect(func(finding: GubbinsFinding) -> void: verified.append(finding))
		var window := 1
		while window <= case["raises_at"]:
			CoreRules._feed(diagnosis, window, cause.call(window))
			window += 1
		var resolved_at := -1
		while window <= case["raises_at"] + CoreRules.WINDOWS * 2 and verified.is_empty():
			CoreRules._feed(diagnosis, window, after.call(window))
			if resolved_at < 0 and not diagnosis.get_verifying().is_empty():
				resolved_at = window
			window += 1
		checks.expect(resolved_at > 0 and verified.size() == 1 and verified[0].is_resolved() and
				verified[0].get_verified_usec() > verified[0].get_resolved_usec(),
				"%s is verified by its guidance once its cause has gone (resolved at %d, verified %s)" %
				[id, resolved_at, verified.size()])


func _check_guidance_faults(checks: Checks) -> void:
	var guidebook := _guidebook([_guidance(&"guide.test.bad", "frame.mean > nope for 2s")])
	var rules: Array[GubbinsRule] = [
		_rule("TEST-NOGUIDE-001", "frame.mean > 1", &"guide.none"),
		_rule("TEST-BADVERIFY-001", "frame.mean > 1", &"guide.test.bad"),
		_rule("TEST-BADVERIFY-002", "frame.mean > 2", &"guide.test.bad"),
	]
	var diagnosis := _diagnosis_of(rules, {"frame.mean": 3.0}, guidebook)
	checks.expect_eq(diagnosis.get_rule_ids().size(), 3, "a rule whose guidance is missing or faulty still loads")
	checks.expect_eq(diagnosis.get_problems(), PackedStringArray([
			"TEST-NOGUIDE-001: guidance_id: names no guidance 'guide.none'",
			"guide.test.bad: verify, column 14: unknown metric 'nope'",
	]), "a missing guidance and a faulty verify clause are each reported once, by id, field and column")


func _check_redactor(checks: Checks) -> void:
	var redactor := GubbinsRedactor.new()
	redactor.project_path = "/" + "work/sample/"
	redactor.user_names = PackedStringArray(["zorbled"])
	redactor.host_names = PackedStringArray(["buildbox-9"])
	var text := redactor.redact("zorbled on buildbox-9 opened /work/sample/levels/a.tscn and /opt/tools/x.bin")
	checks.expect_eq(text, "<user> on <host> opened res://levels/a.tscn and <outside project>",
			"the redactor's binding redacts as its rules say")
	var counts := redactor.get_counts()
	checks.expect_eq(counts.keys(), KINDS, "the counts name every kind, in order")
	checks.expect(counts["user_name"] == 1 and counts["host_name"] == 1 and counts["project_path"] == 1 and
			counts["outside_path"] == 1 and counts["email"] == 0, "the counts are the redaction's (%s)" % counts)

	# The machine's host name as the system gives it, which a desktop launch's environment often lacks (HOSTNAME is a
	# shell's own variable, seldom exported). The environment's host variables are cleared for the one call, so only the
	# system lookup can name the machine, and put back straight after it; the name itself is never printed.
	var saved_hosts := {}
	for variable in HOST_VARIABLES:
		if OS.has_environment(variable):
			saved_hosts[variable] = OS.get_environment(variable)
		OS.unset_environment(variable)
	var game := GubbinsRedactor.for_this_game()
	for variable in HOST_VARIABLES:
		if saved_hosts.has(variable):
			OS.set_environment(variable, saved_hosts[variable])
	var system_host := ""
	if OS.get_name() == "Linux":
		# Read a line, not the whole file: a /proc file reports a length of 0, so get_file_as_string reads nothing.
		var hostname_file := FileAccess.open("/proc/sys/kernel/hostname", FileAccess.READ)
		if hostname_file != null:
			system_host = hostname_file.get_line().strip_edges()
	elif OS.get_name() == "Windows":
		# The NetBIOS name, which Windows also sets as COMPUTERNAME.
		system_host = saved_hosts.get("COMPUTERNAME", "")
	checks.expect(not system_host.is_empty() and game.host_names.has(system_host),
			"it is told the machine's own host name, from the system, with no host name in the environment")
	checks.expect_eq(game.project_path, ProjectSettings.globalize_path("res://"), "it is told the project's folder")
	checks.expect_eq(game.user_path, OS.get_user_data_dir(), "it is told the user data folder")
	checks.expect_eq(game.redact(ProjectSettings.globalize_path("res://tests/check_guide.gd")),
			"res://tests/check_guide.gd", "a path of this project comes back as res://")
	checks.expect_eq(game.redact(OS.get_user_data_dir().path_join("logs/godot.log")), "user://logs/godot.log",
			"a path of the user data folder comes back as user://")


## A finding of `rule` raised over `values`, with its verdict.
static func _finding_of(rule: GubbinsRule, values: Dictionary, verdict: String) -> GubbinsFinding:
	var diagnosis := _diagnosis_of([rule] as Array[GubbinsRule], values)
	diagnosis.metrics.verdict = verdict
	for window in range(1, 30):
		diagnosis.evaluate(window * SECOND)
		if not diagnosis.get_findings().is_empty():
			return diagnosis.get_findings()[0]
	return null


## Evidence of `finding` with fixed facts, the same on every machine.
static func fixed_evidence(finding: GubbinsFinding) -> GubbinsEvidence:
	var evidence := GubbinsEvidence.new()
	evidence.finding = finding
	evidence.engine = "Godot 4.8.0 (stable)"
	evidence.renderer = "forward_plus"
	evidence.platform = "Windows, x86_64"
	evidence.cpu = "AMD, 16 logical cores"
	evidence.gpu = "NVIDIA, discrete"
	evidence.memory = "32 GiB class"
	return evidence


## A redactor told synthetic facts, the same on every machine.
static func fixed_redactor() -> GubbinsRedactor:
	var redactor := GubbinsRedactor.new()
	redactor.project_path = "/" + "work/sample"
	redactor.user_path = "/" + "work/userdata/sample"
	redactor.user_names = PackedStringArray(["zorbled"])
	redactor.host_names = PackedStringArray(["buildbox-9"])
	return redactor


func _check_prompt(checks: Checks) -> void:
	var rules := {}
	for rule in _core_rules():
		rules[rule.id] = rule
	var values := CoreRules.CLEAN.duplicate()
	values["process.mean"] = 6.0
	var finding := _finding_of(rules["CPU-SCRIPT-001"], values, "Game logic: 6.0 of 9.0 ms")
	checks.expect(finding != null and finding.get_verdict() == "Game logic: 6.0 of 9.0 ms",
			"a finding captures the verdict as it was raised")
	if finding == null:
		return
	var evidence := fixed_evidence(finding)
	evidence.node_paths = PackedStringArray(["/root/Main/zorbled_ghost"])
	var builder := GubbinsPromptBuilder.new()
	builder.redactor = fixed_redactor()
	var prompt := builder.build(evidence)
	checks.expect(prompt != null, "a prompt is built")
	if prompt == null:
		return
	var text := prompt.get_text()
	checks.expect_eq(prompt.get_character_count(), text.length(), "its character count is its text's")
	checks.expect_eq(prompt.get_token_estimate(), ceili(text.length() / 4.0), "its tokens are characters / 4, up")
	checks.expect(prompt.get_cut().is_empty() and not prompt.is_truncated() and text.length() <= 12000,
			"a whole prompt fits the default cap uncut")
	checks.expect(not text.contains("zorbled") and text.contains("/root/Main/<user>_ghost") and
			prompt.get_redactions()["user_name"] == 1, "the redactor runs on the whole prompt and counts it")
	for heading in ["## Task", "## What was measured", "## Where the game ran", "## Where it happened",
			"## What the finding means", "## Likely causes", "## Check first", "## Fixes and their trade-offs",
			"## Documentation", "## Verify the fix", "## Constraints", "## Definition of done"]:
		checks.expect(text.contains(heading), "the prompt has its section %s" % heading)
	checks.expect(text.contains("| `process.mean` | 6.00 ms | mean of every frame in the 1 s window |"),
			"a measurement is written with its unit and how it was read")

	# A small cap cuts whole blocks in the template's order and says so.
	builder.max_characters = 3000
	var small := builder.build(evidence)
	checks.expect(small.get_character_count() <= 3000, "a prompt keeps to its cap (%d)" % small.get_character_count())
	checks.expect(not small.get_cut().is_empty() and small.get_cut()[0] == "links",
			"the template's cut order is followed (%s)" % small.get_cut())
	checks.expect(small.get_text().contains("Cut to fit the size cap of 3,000 characters:"),
			"the prompt says what was cut")
	# With no cap of its own, the builder reads the Project Setting.
	var before: Variant = ProjectSettings.get_setting(MAX_SETTING)
	ProjectSettings.set_setting(MAX_SETTING, 3000)
	builder.max_characters = 0
	checks.expect_eq(builder.build(evidence).get_text(), small.get_text(), "the cap is the Project Setting's")
	ProjectSettings.set_setting(MAX_SETTING, before)
	# The labels the cut notice writes pass the host's translate, as every other text of the builder's does.
	var host_before := GubbinsHost.get_installed()
	GubbinsHost.install(LabelHost.new())
	builder.max_characters = 3000
	var translated := builder.build(evidence)
	GubbinsHost.install(host_before)
	checks.expect(translated.get_cut_labels()[0] == LabelHost.LINKS and
			translated.get_text().contains(":** %s" % LabelHost.LINKS),
			"the cut notice's labels are translated (%s)" % translated.get_cut_labels())


func _check_template(checks: Checks) -> void:
	var shipped := GubbinsPromptTemplate.configured()
	checks.expect(shipped != null and shipped.get_problems().is_empty(),
			"the shipped template loads with no fault (%s)" % (shipped.get_problems() if shipped != null else []))
	var faulty := GubbinsPromptTemplate.new()
	faulty.text = "Fix {{rule_id}}\nand {{rule_name}}"
	faulty.cut_order = PackedStringArray(["links", "cut_notice"])
	checks.expect_eq(faulty.get_problems(), PackedStringArray([
			"text, line 2, column 5: no placeholder is named 'rule_name'",
			"cut_order: 'cut_notice' is not a placeholder that can be cut",
	]), "a template's faults are reported by line and column")

	# A rewrite's placeholders are a rewrite's alone: nothing fills them in a finding's prompt.
	var rewrite := GubbinsPromptTemplate.new()
	rewrite.text = "Do {{steps}} for {{rule_id}}"
	rewrite.cut_order = PackedStringArray(["steps"])
	checks.expect_eq(rewrite.kind, GubbinsPromptTemplate.KIND_FINDING, "a template is a finding's unless it says so")
	checks.expect_eq(rewrite.get_problems(), PackedStringArray([
			"text, line 1, column 4: only a rewrite's template may name 'steps'",
			"cut_order: 'steps' is not a placeholder that can be cut",
	]), "a finding's template refuses a rewrite's placeholder")
	rewrite.kind = GubbinsPromptTemplate.KIND_REWRITE
	checks.expect(rewrite.get_problems().is_empty(), "a rewrite's template takes it, and a finding's too (%s)" %
			rewrite.get_problems())
	var physics: GubbinsRule = null
	for rule in _core_rules():
		if rule.id == "PHYS-COST-001":
			physics = rule
	var values := CoreRules.CLEAN.duplicate()
	values["physics.mean"] = 6.0
	var finding := _finding_of(physics, values, "Physics: 6.0 of 9.0 ms")
	checks.expect(finding != null, "PHYS-COST-001 raises for the template's kind")
	var builder := GubbinsPromptBuilder.new()
	builder.redactor = fixed_redactor()
	builder.prompt_template = rewrite
	checks.expect(finding == null or builder.build(fixed_evidence(finding)) == null,
			"a finding's prompt is not built from a rewrite's template")
	checks.expect(ClassDB.class_exists("GubbinsRewriteSource") and
			not ClassDB.can_instantiate("GubbinsRewriteSource") and
			ClassDB.class_has_signal("GubbinsRewriteSource", "advice_changed"),
			"the seam a module gives rewrite advice through is registered")


func _check_evidence(checks: Checks, tree: SceneTree) -> void:
	var rules := {}
	for rule in _core_rules():
		rules[rule.id] = rule
	var values := CoreRules.CLEAN.duplicate()
	values["physics.mean"] = 6.0
	var finding := _finding_of(rules["PHYS-COST-001"], values, "Physics: 6.0 of 9.0 ms")
	if finding == null:
		checks.fail("PHYS-COST-001 did not raise for the evidence bundle")
		return
	var evidence := fixed_evidence(finding)
	evidence.node_paths = PackedStringArray(["/root/Main/zorbled_ghost"])
	var writer := GubbinsEvidenceWriter.new()
	writer.redactor = fixed_redactor()
	var written: Array = []
	writer.written.connect(func(file_name: String, error: int) -> void: written.append([file_name, error]))
	var first := writer.write(evidence)
	var second := writer.write(evidence)
	checks.expect(RegEx.create_from_string("^PHYS-COST-001-\\d{8}-\\d{6}\\.json$").search(first) != null,
			"a bundle is named by its rule and the time (%s)" % first)
	checks.expect_eq(evidence.evidence_file, second, "the evidence names its bundle by its file name")
	checks.expect(not second.is_empty() and second != first,
			"a second bundle, in the same second or not, takes a name of its own (%s, %s)" % [first, second])
	writer.wait()
	checks.expect(not writer.is_writing(), "it has finished writing")
	checks.expect_eq(written, [[first, OK], [second, OK]], "each bundle is announced, written")
	var folder := "user://gubbins/evidence"
	var json_text := FileAccess.get_file_as_string(folder.path_join(first))
	var bundle: Variant = JSON.parse_string(json_text)
	checks.expect(bundle is Dictionary and bundle["rule"]["id"] == "PHYS-COST-001" and
			bundle["finding"]["evidence"]["physics.mean"] == 6.0 and bundle["environment"]["gpu"] == "NVIDIA, discrete",
			"the bundle holds the finding and its environment")
	checks.expect(not json_text.contains("zorbled") and json_text.contains("<user>_ghost"),
			"the bundle is redacted")
	var csv := FileAccess.get_file_as_string(folder.path_join(first.get_basename() + ".csv"))
	checks.expect(csv.begins_with("frame,frame_ms,physics_ms,process_ms,draw_ms,work_ms\n"),
			"the frame history is written beside it as CSV")

	# Not waited for, a bundle is announced on the main thread once its worker is done: its own finish names it. This
	# catches a finish path broken outright (a finish never posted, or its serial never matched); it cannot reproduce
	# the race of a finish run before the pool marks its task complete, which needs a test-only hook into the pool that
	# this suite does not ship. That race is closed by construction: each finish collects its own job by its serial.
	var third := writer.write(evidence)
	for _frame in ANNOUNCE_FRAMES:
		if not writer.is_writing():
			break
		await tree.process_frame
	checks.expect(not writer.is_writing() and written.size() == 3 and written[2] == [third, OK],
			"a bundle not waited for is announced once written (%s)" % [written])
	writer.wait()
	for name in [first, second, third]:
		DirAccess.remove_absolute(folder.path_join(name))
		DirAccess.remove_absolute(folder.path_join(name.get_basename() + ".csv"))


## With Guide off (or Diagnose, which it needs), nothing of it works: no shared guidebook, a guidebook that reads
## nothing, no prompt, no bundle, and a diagnosis that verifies nothing and reports no guidance missing.
func _check_switched_off(checks: Checks, tree: SceneTree, diagnose_runs: bool) -> void:
	checks.expect(not GubbinsModules.is_enabled("guide"), "Guide is switched off")
	checks.expect(GubbinsGuidebook.get_shared() == null, "no shared guidebook while Guide is off")
	var guidebook := GubbinsGuidebook.new()
	checks.expect(guidebook.get_ids().is_empty() and guidebook.get_guidance(&"guide.cpu.script") == null,
			"a guidebook reads nothing while Guide is off")
	var evidence := GubbinsEvidence.new()
	evidence.finding = GubbinsFinding.new()
	checks.expect(GubbinsPromptBuilder.new().build(evidence) == null, "no prompt is built while Guide is off")
	var writer := GubbinsEvidenceWriter.new()
	checks.expect(writer.write(evidence).is_empty() and not writer.is_writing(),
			"no bundle is written while Guide is off")
	if not diagnose_runs:
		return
	var rules: Array[GubbinsRule] = [_rule("TEST-OFF-001", "gpu > budget.gpu_ms", &"guide.cpu.script"),
			_rule("TEST-OFF-002", "gpu > 100", &"guide.none")]
	var diagnosis := _diagnosis_of(rules, {"gpu": 15.0, "budget.gpu_ms": 10.0})
	checks.expect(diagnosis.get_problems().is_empty(), "no guidance is looked up while Guide is off (%s)" %
			diagnosis.get_problems())
	var verified: Array[GubbinsFinding] = []
	diagnosis.finding_verified.connect(func(finding: GubbinsFinding) -> void: verified.append(finding))
	diagnosis.evaluate(SECOND)
	diagnosis.metrics.set_value("gpu", 5.0)
	for window in range(2, 12):
		diagnosis.evaluate(window * SECOND)
	checks.expect(verified.is_empty() and diagnosis.get_verifying().is_empty(),
			"nothing is watched or verified while Guide is off")
	await Checks.frames(tree, 1)
