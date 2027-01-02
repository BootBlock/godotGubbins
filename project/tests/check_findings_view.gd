## The findings view and the prompt preview, driven through their own controls' signals on a scripted diagnosis. The
## regressions each check catches: rows that do not follow a raise, a resolve, a verify or a change of cost, or that
## are not ordered standing, resolved, verified and costliest first (no cost last); a rule raised again that takes a
## second row; a pool that makes new rows for findings it already had rows for; a view that works while hidden (holds
## its diagnosis, listens to it, processes frames or refreshes); a view shown again that misses what was raised while
## it was hidden; guidance shown that is not the selected finding's (its meaning, its links, its verify clause), a
## metadata line whose separator is not a middle dot, a detail that does not say when the selected finding was
## resolved or verified, or a rule with no guidance shown as if it had one; a preview whose copied text is not the
## text it shows, whose size, token or redaction counts or cut are not the builder's, whose cap is not the one the
## prompt was built to, or that is skipped while `gubbins/prompt/preview` is on; a copy with the preview off that
## does not happen at once or does not say so; an evidence export whose file the prompt does not then name; rewrite
## advice (from a scripted source) whose action shows before it is ready or stays after it is not, whose detail is
## another finding's, out of order or left stale, that is asked for again when nothing changed, or that is never
## asked for again after it changed while the view was hidden; a rewrite prompt that is built by another builder or
## from another guidebook, or whose copied text is not the text shown; a source watched while the view is hidden, or
## not let go of; and, with Guide off, a view that makes or holds anything. On its look and motion: a cost whose
## unit is not apart from its figure; a metadata part that can break inside ("raised at 0:05.1"); typed hyphens in
## place of bullets, or numbers that do not hang apart from their text; a list that keeps an empty area below its
## rows; a hover, a selection or a new row that does not ease (a tween that never starts or never ends), that eases
## with reduced motion, or that leaves a tween running; a selection repeated within 150 ms that still eases; and a
## hidden view that leaves a change part way.
## Run with `-- --guide-off` or `-- --diagnose-off` (and the module switched off in override.cfg) to check the
## switched-off view instead.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const CheckGuide := preload("res://tests/check_guide.gd")
const SECOND := 1_000_000
const PREVIEW_SETTING := "gubbins/prompt/preview"
const CORE_RULES := "res://addons/gubbins/rules/core/"
const CLAUSES := "res://tests/clauses.txt"
## Clauses that a game may write, whose brackets change what they say.
const OWN_CLAUSES: Array[String] = [
	"gpu - (process.mean - physics.mean) > 2 for 3s",
	"(gpu + process.mean) * 2 <= 30 for 3s",
	"-(gpu + process.mean) < physics.mean / (gpu + 1) for 3s",
	"(gpu > 1) + (draw_calls > 5 or nodes_processing > 3) >= 1 for 3s",
]
const EVIDENCE_FOLDER := "user://gubbins/evidence"
## The figures of a quiet game: no rule below is raised on them.
const CLEAN := {"gpu": 5.0, "budget.gpu_ms": 10.0, "process.mean": 2.0, "budget.process_ms": 4.0,
		"physics.mean": 1.0, "budget.physics_ms": 3.0}
const ROWS := "Content/Split/List/Rows"
const NBSP := "\u00a0"
## Longer than any eased change of the views (`motion.h`: 250 ms at most), so a change has ended after it.
const PAST_MOTION := 0.4
## A view's width with room for both actions of a row on one line, and one without.
const ROW_WIDTH := 480.0
## Room for the facts and both actions on one line.
const WIDE_WIDTH := 720.0
const NARROW_WIDTH := 300.0
## The title of a row never has less than this, so its words do not stand one on a line.
const TITLE_LEAST_WIDTH := 130.0

## The scripted diagnosis's own clock, ahead of the real one so its windows never run backwards.
var _now := 0


func run(checks: Checks, tree: SceneTree) -> void:
	var args := OS.get_cmdline_user_args()
	if args.has("--guide-off") or args.has("--diagnose-off"):
		await _check_switched_off(checks, tree)
		return
	_now = Time.get_ticks_usec()
	await _check_rows(checks, tree)
	await _check_no_frame_time(checks, tree)
	await _check_evidence(checks, tree)
	await _check_clauses(checks, tree)
	await _check_hidden(checks, tree)
	await _check_empty_list(checks, tree)
	await _check_guidance(checks, tree)
	await _check_preview(checks, tree)
	await _check_preview_off(checks, tree)
	await _check_export(checks, tree)
	await _check_layout(checks, tree)
	await _check_motion(checks, tree)
	await _check_rewrite_advice(checks, tree)
	await _check_rewrite_prompt(checks, tree)
	_check_no_rewrite_source(checks, tree)


## A finding whose cost is known to be nothing, such as a leak: "0.00 ms" and the frame's limit would read as harmless.
func _check_no_frame_time(checks: Checks, tree: SceneTree) -> void:
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	diagnosis.rules = [_rule("TEST-LEAK-001", "gpu > budget.gpu_ms", "0", &"test.gpu")] as Array[GubbinsRule]
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	checks.expect((_row_part(view, 0, "Cost") as Label).text == "none" and not _row_part(view, 0, "Unit").visible,
			"a finding that takes no time of the frame shows none")
	var meta := (_row_part(view, 0, "Meta") as Label).text.replace(NBSP, " ")
	checks.expect(meta.contains("no frame time") and not meta.contains("Bound by"),
			"and says so in place of what limits the frame (%s)" % meta)
	# A cost that is worked out is a time, also while it is 0.
	diagnosis.rules = [_rule("TEST-TIME-001", "gpu > budget.gpu_ms", "gpu - 15", &"test.gpu")] as Array[GubbinsRule]
	_evaluate(diagnosis, {"gpu": 15.0})
	checks.expect_eq((_row_part(view, 0, "Cost") as Label).text, "0.00", "a time of 0 is shown as a time")
	diagnosis.rules = [_rule("TEST-TINY-001", "gpu > budget.gpu_ms", "gpu - 14.999", &"test.gpu")] as Array[GubbinsRule]
	_evaluate(diagnosis, {"gpu": 15.0})
	checks.expect_eq((_row_part(view, 0, "Cost") as Label).text, "< 0.01", "a time too short to show is not 0")
	_evaluate(diagnosis, {"gpu": 14.999})
	checks.expect_eq((_row_part(view, 0, "Cost") as Label).text, "0.00", "and it is 0 when it is gone")
	view.free()
	await tree.process_frame


## The evidence as a person reads it: a name for each figure, not its id, and each value with its unit.
func _check_evidence(checks: Checks, tree: SceneTree) -> void:
	const READ := {
		"nodes": [300.0, "Nodes: 300"],
		"log.per_frame": [0.5, "Log messages a frame: 0.50"],
		"slope(objects, 30s)": [0.0, "Objects, change over 30 s: 0 a second"],
		"slope(orphan_nodes, 5s)": [0.6, "Orphan nodes, change over 5 s: 0.60 a second"],
		"slope(static_memory, 30s)": [20480.0, "Engine memory, change over 30 s: 20.0 KiB a second"],
		"process.mean": [0.004, "Process mean: < 0.01 ms"],
		"budget.process_ms": [8.0, "Process budget: 8.00 ms"],
		"budget.nodes_processing": [1000.0, "Nodes processing budget: 1,000"],
		"sdfgi": [1.0, "SDFGI: on"],
		"gpu_integrated": [0.0, "Integrated GPU: no"],
		"frame_cap": [0.0, "Frame held to: no cap"],
		"compiles_draw": [12.0, "Pipeline compiles (While drawing): 12"],
		"physics.mean": [NAN, "Physics mean: not measured"],
		"slope(max_fps, 5s)": [0.0, "Frame cap, change over 5 s: 0.00 fps a second"],
		"slope('checks/bytes (all), now', 30s)": [2048.0, "checks/bytes (all), now, change over 30 s: 2.0 KiB a second"],
		"gpu / 2": [2.5, "gpu / 2: 2.5"],
	}
	Performance.add_custom_monitor(&"checks/bytes (all), now", func() -> int: return 1, [], Performance.MONITOR_TYPE_MEMORY)
	for expression: String in READ:
		checks.expect_eq("%s: %s" % [GubbinsFigures.get_name_of(expression),
				GubbinsFigures.write_value(expression, READ[expression][0])], READ[expression][1], expression)
	Performance.remove_custom_monitor(&"checks/bytes (all), now")
	for file in ResourceLoader.list_directory(CORE_RULES):
		for expression: String in (load(CORE_RULES + file) as GubbinsRule).evidence:
			if GubbinsFigures.get_missing_module(expression).is_empty():
				checks.expect(GubbinsFigures.get_name_of(expression) != expression, "%s has a name for a person" % expression)
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var rule := _rule("TEST-SCRIPT-001", "process.mean > budget.process_ms", "", &"test.gpu")
	rule.evidence = PackedStringArray(["process.mean", "budget.process_ms"])
	diagnosis.rules = [rule] as Array[GubbinsRule]
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"process.mean": 5.0})
	view.select_finding(view.get_shown_findings()[0])
	checks.expect_eq((view.find_child("Evidence", true, false) as Label).text, "Process mean: 5.00 ms\nProcess budget: 4.00 ms",
			"the detail has the evidence in the rule's order, each value with its unit")
	view.free()
	await tree.process_frame


## Each clause of the core pack in words, against the recorded text (`--update-golden` records it): first when each rule
## raises its finding, then when its fix is verified. The clauses of `OWN_CLAUSES` come after them. A clause with an operator or a unit that comes out wrong shows here.
func _check_clauses(checks: Checks, tree: SceneTree) -> void:
	if not GubbinsModules.is_enabled("counters"):
		return # The video memory has no name and no unit then.
	var guidebook := GubbinsGuidebook.new()
	var core := GubbinsGuidebook.get_shared()
	var guidance: Array[GubbinsGuidance] = []
	var rules: Array[GubbinsRule] = []
	for file in ResourceLoader.list_directory(CORE_RULES):
		var rule := load(CORE_RULES + file) as GubbinsRule
		for clause: String in [rule.trigger, core.get_guidance(rule.guidance_id).verify]:
			var id := StringName("test.%02d" % guidance.size())
			rules.append(_rule("%s %d" % [rule.id, guidance.size() % 2], "gpu > budget.gpu_ms", "0", id))
			guidance.append(_guidance(id, clause))
	for clause in OWN_CLAUSES:
		var id := StringName("test.%02d" % guidance.size())
		rules.append(_rule("OWN-%d" % guidance.size(), "gpu > budget.gpu_ms", "0", id))
		guidance.append(_guidance(id, clause))
	guidebook.guidance = guidance
	var diagnosis := _diagnosis(guidebook)
	diagnosis.rules = rules
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	var texts := PackedStringArray()
	for finding in view.get_shown_findings():
		view.select_finding(finding)
		texts.append("%s\n%s\n" % [finding.get_rule_id(), (view.get_node("Content/Split/Guidance/Detail/Body/Text4") as Label).text])
	texts.sort()
	var text := "\n".join(texts)
	if OS.get_cmdline_user_args().has("--update-golden"):
		FileAccess.open(CLAUSES, FileAccess.WRITE).store_string(text)
	checks.expect_eq(text, FileAccess.get_file_as_string(CLAUSES), "the clauses in words")
	view.free()
	await tree.process_frame


static func _rule(id: String, trigger: String, cost: String, guidance_id: StringName) -> GubbinsRule:
	var rule := GubbinsRule.new()
	rule.id = id
	rule.title = StringName("Title of " + id)
	rule.trigger = trigger
	rule.cost = cost
	rule.guidance_id = guidance_id
	return rule


static func _guidance(id: StringName, verify: String) -> GubbinsGuidance:
	var guidance := GubbinsGuidance.new()
	guidance.id = id
	guidance.title = "Guidance " + String(id)
	guidance.meaning = "What %s means." % id
	guidance.causes = PackedStringArray(["A cause of %s." % id])
	guidance.first_checks = PackedStringArray(["A check of %s." % id])
	var fix := GubbinsGuidanceFix.new()
	fix.action = "Fix %s." % id
	fix.trade_off = "It costs a little."
	guidance.fixes = [fix] as Array[GubbinsGuidanceFix]
	var link := GubbinsGuidanceLink.new()
	link.title = "Docs of %s" % id
	link.url = "https://docs.godotengine.org/en/stable/%s.html" % id
	guidance.links = [link] as Array[GubbinsGuidanceLink]
	guidance.verify = verify
	return guidance


## A guidebook for the rules below: the GPU's and the script's have guidance; the physics rule names none it knows.
static func _guidebook() -> GubbinsGuidebook:
	var guidebook := GubbinsGuidebook.new()
	guidebook.guidance = [_guidance(&"test.gpu", "gpu <= budget.gpu_ms * 0.9 for 2s"),
			_guidance(&"test.script", "process.mean <= budget.process_ms for 2s")] as Array[GubbinsGuidance]
	return guidebook


## A diagnosis of three rules over scripted figures: the GPU's and the script's cost their excess, the physics rule
## has no cost.
static func _diagnosis(guidebook: GubbinsGuidebook) -> GubbinsDiagnosis:
	var diagnosis := GubbinsDiagnosis.new()
	var metrics := GubbinsScriptedMetrics.new()
	metrics.values = CLEAN.duplicate()
	diagnosis.metrics = metrics
	diagnosis.rules = [_rule("TEST-GPU-001", "gpu > budget.gpu_ms", "gpu - budget.gpu_ms", &"test.gpu"),
			_rule("TEST-SCRIPT-001", "process.mean > budget.process_ms", "process.mean - budget.process_ms",
					&"test.script"),
			_rule("TEST-PHYS-001", "physics.mean > budget.physics_ms", "", &"test.none")] as Array[GubbinsRule]
	diagnosis.verify_source = guidebook
	return diagnosis


func _evaluate(diagnosis: GubbinsDiagnosis, values: Dictionary = {}) -> void:
	for id: String in values:
		diagnosis.metrics.set_value(id, values[id])
	_now += SECOND
	diagnosis.evaluate(_now)


## An empty list does not say that all is well while the overview shows that the frames are not: it reads the same state.
func _check_empty_list(checks: Checks, tree: SceneTree) -> void:
	const WELL := "No findings. The tool found no problem so far."
	var host := GubbinsHost.new()
	GubbinsHost.install(host)
	host.budgets = _frame_budget(1e6)
	# Held as an open overview holds it, so a change of the budgets does not clear the frames.
	GubbinsProbes.get_shared().acquire_sampler()
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.rules = [_rule("TEST-FRAME-001", "frame.mean > 1000000", "", &"test.none")] as Array[GubbinsRule]
	var view := _shown_view(tree, diagnosis, _guidebook())
	var empty := view.find_child("Empty", true, false) as Label
	await Checks.frames(tree, 5)
	diagnosis.evaluate(Time.get_ticks_usec())
	checks.expect_eq(empty.text, WELL, "a game within its budget has no findings")
	# One long frame among short ones.
	OS.delay_msec(400)
	await Checks.frames(tree, 30)
	host.budgets = _frame_budget(100.0)
	diagnosis.evaluate(Time.get_ticks_usec())
	checks.expect_eq(empty.text, "No cause found yet. Some frames take much longer.", "uneven frames without a finding are told")
	host.budgets = _frame_budget(0.0001)
	diagnosis.evaluate(Time.get_ticks_usec())
	checks.expect_eq(empty.text, "No cause found yet. The mean frame takes too long.", "and so are frames over their budget")
	host.budgets = _frame_budget(1e6)
	diagnosis.evaluate(Time.get_ticks_usec())
	checks.expect_eq(empty.text, WELL, "and it goes when they are well again")
	# The normal rules read the frames. Where no rule does, the state of earlier rules does not stay.
	host.budgets = _frame_budget(0.0001)
	diagnosis.rules = [load(CORE_RULES + "01_cpu_script.tres")] as Array[GubbinsRule]
	diagnosis.evaluate(Time.get_ticks_usec())
	await Checks.frames(tree, 5)
	diagnosis.evaluate(Time.get_ticks_usec())
	checks.expect_eq(empty.text, "No cause found yet. The mean frame takes too long.", "a rule of the core pack reads the frames")
	diagnosis.rules = [_rule("TEST-NODES-001", "nodes > 1000000", "", &"test.none")] as Array[GubbinsRule]
	diagnosis.evaluate(Time.get_ticks_usec())
	checks.expect_eq(empty.text, WELL, "rules that read no frames do not keep the state of the rules before")
	view.free()
	GubbinsProbes.get_shared().release_sampler()
	GubbinsHost.install(null)
	await tree.process_frame


static func _frame_budget(frame_ms: float) -> GubbinsBudget:
	var budgets := GubbinsBudget.new()
	budgets.tiers = {&"default": {&"frame_ms": frame_ms}}
	return budgets


## A view of `diagnosis` shown in the tree.
static func _shown_view(tree: SceneTree, diagnosis: GubbinsDiagnosis, guidebook: GubbinsGuidebook) -> GubbinsFindingsView:
	var view := GubbinsFindingsView.new()
	view.diagnosis = diagnosis
	view.guidebook = guidebook
	view.size = Vector2(480, 640)
	tree.root.add_child(view)
	return view


static func _ids(view: GubbinsFindingsView) -> PackedStringArray:
	var ids := PackedStringArray()
	for finding: GubbinsFinding in view.get_shown_findings():
		ids.append(finding.get_rule_id())
	return ids


## A part of the row at `row`: its `Select` button, its `Hover` and `Selected` layers, or a part of one of its lines.
static func _row_part(view: GubbinsFindingsView, row: int, part: String) -> Control:
	var box := "%s/Row%d/Box/" % [ROWS, row]
	match part:
		"Select", "Hover", "Selected":
			return view.get_node(box + part) as Control
		"Cost", "Unit":
			return view.get_node(box + "Pad/Body/Head/Figure/" + part) as Control
		"Severity", "Title":
			return view.get_node(box + "Pad/Body/Head/Line/" + part) as Control
		"Copy", "Rewrite":
			return view.get_node(box + "Pad/Body/Footer/" + part) as Control
	return view.get_node(box + "Pad/Body/Footer/About/" + part) as Control


func _check_rows(checks: Checks, tree: SceneTree) -> void:
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	checks.expect(view.is_active() and diagnosis.is_held(), "a shown view holds its diagnosis")
	checks.expect(view.get_shown_findings().is_empty() and view.get_pool_size() == 0, "no finding, no row")

	_evaluate(diagnosis, {"gpu": 15.0, "process.mean": 5.0})
	checks.expect_eq(_ids(view), PackedStringArray(["TEST-GPU-001", "TEST-SCRIPT-001"]),
			"raised findings are listed costliest first")
	checks.expect_eq((_row_part(view, 0, "Title") as Label).text, "Title of TEST-GPU-001", "a row shows its title")
	checks.expect_eq((_row_part(view, 0, "Cost") as Label).text, "5.00", "a row shows its cost's figure")
	checks.expect_eq((_row_part(view, 0, "Unit") as Label).text, "ms over budget", "and what it is a time of, apart, so the figures align")
	checks.expect_eq((_row_part(view, 0, "State") as Label).text, "standing", "a raised finding stands")
	var first_row := _row_part(view, 0, "Select").get_instance_id()

	_evaluate(diagnosis, {"process.mean": 14.0})
	checks.expect_eq(_ids(view), PackedStringArray(["TEST-SCRIPT-001", "TEST-GPU-001"]),
			"a change of cost re-ranks the rows")
	checks.expect_eq((_row_part(view, 0, "Cost") as Label).text, "10.00", "a row's cost follows the diagnosis")

	_evaluate(diagnosis, {"physics.mean": 9.0})
	checks.expect_eq(_ids(view), PackedStringArray(["TEST-SCRIPT-001", "TEST-GPU-001", "TEST-PHYS-001"]),
			"a finding with no cost ranks last")
	checks.expect(((_row_part(view, 2, "Cost") as Label).text == "not measured" and
			not _row_part(view, 2, "Unit").visible), "a finding whose cost nobody can tell says so, with no unit")

	_evaluate(diagnosis, {"gpu": 5.0})
	checks.expect_eq(_ids(view), PackedStringArray(["TEST-SCRIPT-001", "TEST-PHYS-001", "TEST-GPU-001"]),
			"a resolved finding follows the standing ones")
	checks.expect_eq((_row_part(view, 2, "State") as Label).text, "resolved", "a resolved finding says so")
	var resolved: GubbinsFinding = view.get_shown_findings()[2]
	for window in 3:
		_evaluate(diagnosis)
	checks.expect(resolved.is_verified(), "the resolved finding's fix is verified")
	checks.expect_eq((_row_part(view, 2, "State") as Label).text, "verified", "a verified finding says so")

	# Raised again, the rule keeps its one row, and the pool makes none.
	_evaluate(diagnosis, {"gpu": 13.0})
	var findings := view.get_shown_findings()
	checks.expect(findings.size() == 3 and findings[1].get_rule_id() == "TEST-GPU-001" and findings[1] != resolved,
			"a rule raised again shows its new finding in its one row (%s)" % _ids(view))
	checks.expect_eq(view.get_pool_size(), 3, "the pool holds as many rows as findings were ever shown at once")
	checks.expect_eq(_row_part(view, 0, "Select").get_instance_id(), first_row, "a row is reused, never remade")
	checks.expect(not view.is_processing() and not view.is_physics_processing(), "a view never processes a frame")
	view.free()
	checks.expect(not diagnosis.is_held(), "a view let go lets go of its diagnosis")


func _check_hidden(checks: Checks, tree: SceneTree) -> void:
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var before := Checks.frame_connections(tree)
	var view := _shown_view(tree, diagnosis, guidebook)
	view.hide()
	var refreshes := view.get_refresh_count()
	checks.expect(not view.is_active() and not diagnosis.is_held(), "a hidden view lets go of its diagnosis")
	checks.expect(diagnosis.finding_raised.get_connections().is_empty() and
			diagnosis.costs_changed.get_connections().is_empty() and
			diagnosis.frame_state_changed.get_connections().is_empty(), "a hidden view listens to nothing")
	checks.expect_eq(Checks.frame_connections(tree), before, "a hidden view leaves no frame connection")
	_evaluate(diagnosis, {"gpu": 15.0})
	_evaluate(diagnosis, {"gpu": 16.0})
	await Checks.frames(tree, 2)
	checks.expect_eq(view.get_refresh_count(), refreshes, "a hidden view does no work")
	checks.expect(view.get_shown_findings().is_empty(), "a hidden view lists nothing new")
	view.show()
	checks.expect_eq(_ids(view), PackedStringArray(["TEST-GPU-001"]),
			"a view shown again lists what was raised while it was hidden")
	checks.expect_eq(view.get_refresh_count(), refreshes + 1, "showing it refreshes it once")
	tree.root.remove_child(view)
	checks.expect(not view.is_active() and not diagnosis.is_held(), "a view out of the tree does no work")
	view.free()


func _check_guidance(checks: Checks, tree: SceneTree) -> void:
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0, "physics.mean": 9.0})
	checks.expect_eq(view.get_node("Content/Split/Guidance/Detail/Hint").visible, true,
			"with nothing selected, the view says to select a finding")
	(_row_part(view, 0, "Select") as Button).pressed.emit()
	var shown := view.get_shown_guidance()
	checks.expect(shown != null and shown.id == &"test.gpu", "the guidance shown is the selected finding's")
	var body := "Content/Split/Guidance/Detail/Body/"
	checks.expect_eq(view.get_node(body + "Text0").text, "What test.gpu means.", "its meaning is shown")
	checks.expect_eq((view.get_node(body + "Links/Link0") as LinkButton).uri,
			"https://docs.godotengine.org/en/stable/test.gpu.html", "its link opens its address")
	checks.expect_eq(view.get_node(body + "Text4").text.split("\n"), PackedStringArray([
			"After the finding resolves, the fix is verified when this stays true for 2 s:",
			"GPU: at most 10.80 ms (90 % of its budget)"]), "its verify clause is shown in words")
	checks.expect_eq((view.get_node(body + "Text3/Item0/Text") as Label).text,
			"Fix test.gpu. Trade-off: It costs a little.", "its fixes are shown with their trade-offs")
	checks.expect_eq((view.get_node(body + "Text3/Item0/Mark") as Label).text, "1.",
			"a fix's number hangs apart from its text")
	checks.expect_eq((view.get_node(body + "Text1/Item0/Mark") as Label).text, "\u2022",
			"a cause is marked with a bullet, not a typed hyphen")
	checks.expect_eq((view.get_node(body + "Text1/Item0/Text") as Label).text, "A cause of test.gpu.",
			"and its text is the cause alone")
	checks.expect((_row_part(view, 0, "Select") as Button).button_pressed and
			not (_row_part(view, 1, "Select") as Button).button_pressed, "the selected row is shown pressed")

	var gpu: GubbinsFinding = view.get_selected_finding()
	var meta := view.get_node(body + "Head/Meta") as Label
	checks.expect(meta.text.begins_with("TEST-GPU-001  ·  "),
			"the metadata line parts its facts with a middle dot (%s)" % meta.text)
	checks.expect(meta.text.contains("raised" + NBSP + "at" + NBSP) and not meta.text.contains("raised at"),
			"a metadata part never breaks inside: its spaces do not break (%s)" % meta.text)
	checks.expect(not meta.text.contains("resolved" + NBSP + "at"),
			"a standing finding's detail names no time it was resolved")
	_evaluate(diagnosis, {"gpu": 5.0})
	checks.expect(gpu.is_resolved() and meta.text.contains("resolved" + NBSP + "at"),
			"the selected finding's detail says when it was resolved (%s)" % meta.text)
	for window in 3:
		_evaluate(diagnosis)
	checks.expect(gpu.is_verified() and meta.text.contains("verified" + NBSP + "at"),
			"the selected finding's detail says when it was verified (%s)" % meta.text)

	# The physics finding still stands, so it is now listed first.
	(_row_part(view, 0, "Select") as Button).pressed.emit()
	checks.expect(view.get_shown_guidance() == null and view.get_selected_finding().get_rule_id() == "TEST-PHYS-001",
			"a rule whose guidance is unknown shows none")
	checks.expect_eq(view.get_node(body + "Text0").text, "No guidance is installed for this rule.",
			"and says so")
	checks.expect(not view.get_node(body + "Links").visible, "and shows no links")
	view.free()


## Evidence of a finding raised by the view's diagnosis, with fixed facts and a user's name in a node path.
static func _named_evidence(finding: GubbinsFinding) -> GubbinsEvidence:
	var evidence := CheckGuide.fixed_evidence(finding)
	evidence.node_paths = PackedStringArray(["/root/Main/zorbled_ghost"])
	return evidence


func _check_preview(checks: Checks, tree: SceneTree) -> void:
	ProjectSettings.set_setting(PREVIEW_SETTING, true)
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	var copied: Array = []
	view.prompt_copied.connect(func(finding: GubbinsFinding, text: String, to_clipboard: bool,
			previewed: bool) -> void: copied.append([finding, text, to_clipboard, previewed]))
	(_row_part(view, 0, "Copy") as Button).pressed.emit()
	var preview := view.get_preview()
	checks.expect(preview != null and preview.visible, "Copy prompt for an agent opens the preview")
	checks.expect(copied.is_empty(), "nothing is copied before the preview's Copy")
	if preview == null:
		view.free()
		return
	var prompt := preview.get_prompt()
	checks.expect(prompt != null and preview.get_shown_text() == prompt.get_text() and
			prompt.get_text().contains("TEST-GPU-001"), "the preview shows the finding's prompt")
	var size_text := preview.get_size_text()
	checks.expect(size_text.begins_with(Checks.count_text(prompt.get_character_count()) + " characters") and
			size_text.contains("about %s tokens" % Checks.count_text(prompt.get_token_estimate())),
			"the size and the token estimate shown are the prompt's (%s)" % size_text)
	preview.get_ok_button().pressed.emit()
	checks.expect(copied.size() == 1 and copied[0][0] == view.get_shown_findings()[0] and copied[0][3],
			"the preview's Copy copies the previewed finding's prompt")
	checks.expect(not copied.is_empty() and copied[0][1] == preview.get_shown_text(),
			"the text copied is exactly the text shown")
	checks.expect(not copied.is_empty() and copied[0][2] == DisplayServer.has_feature(DisplayServer.FEATURE_CLIPBOARD),
			"it says whether a clipboard took it")
	checks.expect(not preview.visible, "the preview closes once it has copied")

	# What the preview says of the redactions and the cut is what the builder did.
	var builder := GubbinsPromptBuilder.new()
	builder.redactor = CheckGuide.fixed_redactor()
	builder.guidebook = guidebook
	var evidence := _named_evidence(view.get_shown_findings()[0])
	var whole := builder.build(evidence)
	preview.builder = builder
	preview.open(evidence, whole)
	checks.expect(whole.get_redactions()["user_name"] == 1 and preview.get_redaction_text() == "Redacted: user names 1.",
			"the redactions shown are the builder's counts (%s)" % preview.get_redaction_text())
	checks.expect_eq(preview.get_cut_text(), "Nothing was cut.", "a whole prompt says nothing was cut")
	var cap := whole.get_character_count() - 1
	builder.max_characters = cap
	var small := builder.build(evidence)
	# The builder's cap moves on: the preview shows the cap the prompt was built to, the prompt's own.
	builder.max_characters = 0
	preview.open(evidence, small)
	checks.expect_eq(small.get_max_characters(), cap, "a prompt carries the cap it was built to")
	checks.expect(preview.get_size_text().contains("characters of a cap of %s," % Checks.count_text(cap)),
			"the cap shown is the prompt's own (%s)" % preview.get_size_text())
	var labels := small.get_cut_labels()
	checks.expect(not labels.is_empty() and labels.size() == small.get_cut().size() and
			small.get_text().contains(":** %s." % ", ".join(labels)),
			"the prompt's cut notice lists its cut labels (%s)" % labels)
	checks.expect_eq(preview.get_cut_text(), "Cut to fit the size cap: %s." % ", ".join(labels),
			"the cut shown is the builder's, by the labels its notice writes")
	preview.hide()
	view.free()


func _check_preview_off(checks: Checks, tree: SceneTree) -> void:
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	var copied: Array = []
	view.prompt_copied.connect(func(finding: GubbinsFinding, text: String, to_clipboard: bool,
			previewed: bool) -> void: copied.append([finding, text, to_clipboard, previewed]))
	ProjectSettings.set_setting(PREVIEW_SETTING, false)
	(_row_part(view, 0, "Copy") as Button).pressed.emit()
	ProjectSettings.set_setting(PREVIEW_SETTING, true)
	checks.expect(copied.size() == 1 and not copied[0][3] and copied[0][1].contains("TEST-GPU-001"),
			"with the preview off, the prompt is copied at once")
	var status := view.get_status()
	checks.expect(status.contains("without a preview") if DisplayServer.has_feature(DisplayServer.FEATURE_CLIPBOARD)
			else status.contains("no clipboard"), "and the view says so (%s)" % status)
	var preview := view.get_preview()
	checks.expect(not preview.visible, "and the preview is not shown")
	view.free()


func _check_export(checks: Checks, tree: SceneTree) -> void:
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	(_row_part(view, 0, "Copy") as Button).pressed.emit()
	var preview := view.get_preview()
	checks.expect(not preview.get_prompt().get_text().contains(".json"), "a prompt names no bundle before an export")
	preview.get_export_button().pressed.emit()
	checks.expect(preview.is_exporting() and preview.get_export_button().disabled,
			"an export is written in the background")
	for frame in 600:
		if not preview.is_exporting():
			break
		await tree.process_frame
	var file: String = preview.get_evidence().evidence_file
	checks.expect(not preview.is_exporting() and file.begins_with("TEST-GPU-001-") and file.ends_with(".json"),
			"the export finishes with its file (%s)" % file)
	checks.expect(preview.get_prompt().get_text().contains("`%s`" % file) and
			preview.get_shown_text() == preview.get_prompt().get_text(), "the prompt shown then names the bundle")
	checks.expect(preview.get_export_text().contains(file), "the preview says where it was written")
	checks.expect(FileAccess.file_exists(EVIDENCE_FOLDER.path_join(file)), "the bundle is on disk")
	DirAccess.remove_absolute(EVIDENCE_FOLDER.path_join(file))
	DirAccess.remove_absolute(EVIDENCE_FOLDER.path_join(file.get_basename() + ".csv"))
	preview.hide()
	view.free()


const REWRITE := "Content/Split/Guidance/Detail/Body/Rewrite"


## The advice a module gives once it has measured a hot path.
static func _ready_advice() -> Dictionary:
	return {
		"recommended": "C++ in a GDExtension.",
		"strength": "strong",
		"hot_path": "swarm.step",
		"gain": "Not yet measured.",
		"steps": PackedStringArray(["Skip what is out of view.", "Work out the angle from the time."]),
		"why_not": PackedStringArray(["C++: it ranks after the GPU."]),
		"sources": PackedStringArray(["The scope swarm.step.", "The script's source."]),
	}


## A list of the rewrite advice as the detail shows it, or empty while it is hidden.
static func _advice_list(view: GubbinsFindingsView, list: int) -> String:
	var box := view.get_node("%s/Text%d" % [REWRITE, list]) as Control
	if not box.visible or not (view.get_node("%s/Heading%d" % [REWRITE, list]) as Label).visible:
		return ""
	var lines := ""
	for item: Control in box.get_children():
		if item.visible:
			lines += "%s %s\n" % [(item.get_node("Mark") as Label).text, (item.get_node("Text") as Label).text]
	return lines


## The first row of `view`, both of its actions shown: its whole title shows, its facts stay on one line, the actions
## share that line where there is room, and go under it where there is none.
func _check_row_lines(checks: Checks, tree: SceneTree, view: GubbinsFindingsView) -> void:
	var size_before := view.size
	var meta := _row_part(view, 0, "Meta") as Label
	var copy := _row_part(view, 0, "Copy")
	var rewrite := _row_part(view, 0, "Rewrite")
	var title := _row_part(view, 0, "Title") as Label
	for width: float in [WIDE_WIDTH, ROW_WIDTH, NARROW_WIDTH]:
		view.size.x = width
		await Checks.frames(tree, 3)
		checks.expect_eq(title.get_visible_line_count(), title.get_line_count(), "each line of the title shows, %d wide" % width)
		checks.expect(title.size.x >= TITLE_LEAST_WIDTH, "the cost leaves the title its width (%.0f px), %d wide" % [title.size.x, width])
		checks.expect_eq(meta.get_line_count(), 1, "the facts stay on one line, %d wide" % width)
		checks.expect_eq(is_equal_approx(copy.global_position.y, rewrite.global_position.y), width == WIDE_WIDTH,
				"the two actions share a line where there is room, %d wide" % width)
		for action: Control in [copy, rewrite]:
			checks.expect(view.get_global_rect().encloses(action.get_global_rect()), "%s is inside the view, %d wide" % [action.name, width])
			checks.expect(not action.get_global_rect().intersects(meta.get_global_rect()), "%s is clear of the facts, %d wide" % [action.name, width])
		checks.expect(not copy.get_global_rect().intersects(rewrite.get_global_rect()), "the actions are clear of each other, %d wide" % width)
	view.size = size_before
	await Checks.frames(tree, 3)


func _check_rewrite_advice(checks: Checks, tree: SceneTree) -> void:
	var source := GubbinsScriptedRewriteSource.new()
	source.install()
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	checks.expect_eq(source.get_watch_count(diagnosis), 1, "a shown view has its diagnosis watched for advice")
	_evaluate(diagnosis, {"gpu": 15.0, "process.mean": 5.0})
	var gpu: GubbinsFinding = view.get_shown_findings()[0]
	var script: GubbinsFinding = view.get_shown_findings()[1]
	var gpu_action := _row_part(view, 0, "Rewrite") as Button
	var script_action := _row_part(view, 1, "Rewrite") as Button
	var box := view.get_node(REWRITE) as Control
	var summary := view.get_node(REWRITE + "/Summary") as Label
	view.select_finding(gpu)
	checks.expect(not gpu_action.visible and not box.visible, "a finding with no advice shows none")

	source.set_advice(gpu, GubbinsScriptedRewriteSource.STATE_GATHERING)
	checks.expect(not gpu_action.visible and box.visible and not summary.text.is_empty() and
			_advice_list(view, 0).is_empty(), "advice still being gathered says so and offers no prompt")
	source.set_advice(gpu, GubbinsScriptedRewriteSource.STATE_UNKNOWN, {"reason": "No scope is around it."})
	checks.expect(not gpu_action.visible and box.visible and summary.text == "No scope is around it.",
			"advice that cannot be given says why (%s)" % summary.text)

	var row_box := view.get_node(ROWS + "/Row0/Box") as Control
	var width := row_box.get_combined_minimum_size().x
	source.set_advice(gpu, GubbinsScriptedRewriteSource.STATE_READY, _ready_advice())
	checks.expect_eq(row_box.get_combined_minimum_size().x, width, "a second action does not widen the row")
	await _check_row_lines(checks, tree, view)
	checks.expect(gpu_action.visible and not script_action.visible,
			"Copy rewrite prompt is on the row whose advice is ready, and on no other")
	var host := GubbinsHost.get_installed()
	var before: int = host.motion
	host.motion = GubbinsHost.MOTION_REDUCED
	var hovers: Array[Control] = [gpu_action.get_node("Hover"), _row_part(view, 0, "Copy").get_node("Hover")]
	gpu_action.mouse_entered.emit()
	checks.expect(is_equal_approx(hovers[0].modulate.a, 1.0) and is_equal_approx(hovers[1].modulate.a, 0.0),
			"hovered, it shows its own hover and not its neighbour's")
	gpu_action.mouse_exited.emit()
	checks.expect(is_equal_approx(hovers[0].modulate.a, 0.0), "and drops it once the pointer leaves")
	host.motion = before
	checks.expect_eq(summary.text, "Recommended: C++ in a GDExtension.\nStrength: strong\nHot path: swarm.step\n" +
			"Expected gain: Not yet measured.", "the detail starts with what is recommended")
	checks.expect_eq(_advice_list(view, 0), "1. Skip what is out of view.\n2. Work out the angle from the time.\n",
			"then the steps before it, in their order")
	checks.expect_eq(_advice_list(view, 1), "\u2022 C++: it ranks after the GPU.\n", "then why the others were not chosen")
	checks.expect_eq(_advice_list(view, 2), "\u2022 The scope swarm.step.\n\u2022 The script's source.\n",
			"then what it rests on")
	source.set_advice(gpu, GubbinsScriptedRewriteSource.STATE_NOT_WORTH_IT, _ready_advice())
	checks.expect(not gpu_action.visible and summary.text.begins_with("Recommended: ") and
			not _advice_list(view, 1).is_empty() and not _advice_list(view, 2).is_empty(),
			"advice that no change is worth it is shown with its reasons, and offers no prompt")
	source.set_advice(gpu, GubbinsScriptedRewriteSource.STATE_READY, _ready_advice())
	view.select_finding(script)
	checks.expect(not box.visible, "another finding does not show it")
	view.select_finding(gpu)
	checks.expect(box.visible and summary.text.contains("swarm.step"), "selected again, the finding shows its advice")

	# Only news of the advice has it asked for again, not a new cost.
	var asked := source.get_ask_count()
	_evaluate(diagnosis, {"gpu": 16.0, "process.mean": 5.5})
	checks.expect_eq(source.get_ask_count(), asked, "a change of cost does not ask for the advice again")
	checks.expect(gpu_action.visible, "and the action stays")

	view.hide()
	checks.expect(source.get_watch_count(diagnosis) == 0 and source.advice_changed.get_connections().is_empty(),
			"a hidden view has nothing watched and listens to no advice")
	source.set_advice(gpu, GubbinsScriptedRewriteSource.STATE_NONE)
	source.set_advice(script, GubbinsScriptedRewriteSource.STATE_READY, _ready_advice())
	view.show()
	checks.expect(source.get_watch_count(diagnosis) == 1 and not gpu_action.visible and script_action.visible and
			not box.visible, "a view shown again shows the advice that changed while it was hidden")
	source.set_advice(script, GubbinsScriptedRewriteSource.STATE_NONE)
	checks.expect(not script_action.visible, "advice withdrawn takes its action away")
	view.free()
	checks.expect_eq(source.get_watch_count(diagnosis), 0, "a view let go lets go of its watch")
	source.uninstall()


func _check_rewrite_prompt(checks: Checks, tree: SceneTree) -> void:
	ProjectSettings.set_setting(PREVIEW_SETTING, true)
	var source := GubbinsScriptedRewriteSource.new()
	source.install()
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	var finding: GubbinsFinding = view.get_shown_findings()[0]
	var copied: Array = []
	var others: Array = []
	view.rewrite_prompt_copied.connect(func(of: GubbinsFinding, text: String, to_clipboard: bool,
			previewed: bool) -> void: copied.append([of, text, to_clipboard, previewed]))
	view.prompt_copied.connect(func(_of: GubbinsFinding, text: String, _to_clipboard: bool,
			_previewed: bool) -> void: others.append(text))
	view.copy_rewrite_prompt(finding)
	checks.expect(not view.get_preview().visible and not view.get_status().is_empty(),
			"with nothing prepared, no prompt is shown and the view says so")
	checks.expect(GubbinsPrompt.of_rewrite(finding) == null, "and a script gets none")

	# The source's builder is a finding's here: a view takes whatever builder it is given, so its text marks it.
	var template := GubbinsPromptTemplate.new()
	template.text = "Rewrite for {{rule_id}}.\n\n{{evidence_file}}"
	var builder := GubbinsPromptBuilder.new()
	builder.prompt_template = template
	builder.redactor = CheckGuide.fixed_redactor()
	source.set_prepared(finding, CheckGuide.fixed_evidence(finding), builder)
	source.set_advice(finding, GubbinsScriptedRewriteSource.STATE_READY, _ready_advice())
	(_row_part(view, 0, "Rewrite") as Button).pressed.emit()
	var preview := view.get_preview()
	checks.expect(preview.visible and copied.is_empty(), "Copy rewrite prompt opens the preview and copies nothing yet")
	checks.expect_eq(preview.get_shown_text().strip_edges(), "Rewrite for TEST-GPU-001.",
			"the preview shows the prompt of the source's builder")
	preview.get_export_button().pressed.emit()
	for frame in 600:
		if not preview.is_exporting():
			break
		await tree.process_frame
	var file: String = preview.get_evidence().evidence_file
	checks.expect(not preview.is_exporting() and preview.get_shown_text().begins_with("Rewrite for TEST-GPU-001.") and
			not file.is_empty() and preview.get_shown_text().contains(file),
			"once a bundle is written, the same builder names it (%s)" % file)
	preview.get_ok_button().pressed.emit()
	checks.expect(copied.size() == 1 and copied[0][0] == finding and copied[0][1] == preview.get_shown_text() and
			copied[0][3], "the rewrite prompt copied is exactly the text shown")
	checks.expect(others.is_empty(), "a rewrite prompt is not announced as a finding's")
	DirAccess.remove_absolute(EVIDENCE_FOLDER.path_join(file))
	DirAccess.remove_absolute(EVIDENCE_FOLDER.path_join(file.get_basename() + ".csv"))

	(_row_part(view, 0, "Copy") as Button).pressed.emit()
	checks.expect(preview.visible and not preview.get_shown_text().begins_with("Rewrite for"),
			"the finding's own prompt still comes from the view's builder")
	preview.get_ok_button().pressed.emit()
	checks.expect(others.size() == 1 and copied.size() == 1, "and is announced as one")

	template.text = "Rewrite for {{rule_id}}.\n\n{{meaning}}"
	ProjectSettings.set_setting(PREVIEW_SETTING, false)
	(_row_part(view, 0, "Rewrite") as Button).pressed.emit()
	ProjectSettings.set_setting(PREVIEW_SETTING, true)
	checks.expect(copied.size() == 2 and not copied[1][3] and copied[1][1].begins_with("Rewrite for"),
			"with the preview off, the rewrite prompt is copied at once")
	checks.expect(copied[1][1].contains(String(guidebook.get_guidance(&"test.gpu").meaning)),
			"the rewrite prompt takes its guidance from the view's own guidebook (%s)" % copied[1][1])
	checks.expect_eq(GubbinsPrompt.of_rewrite(finding).get_text(), copied[1][1],
			"a script gets the rewrite prompt that the button copies")
	view.free()
	source.uninstall()


## A source that does not serve (its module is off) is not asked or watched, and no advice shows.
func _check_no_rewrite_source(checks: Checks, tree: SceneTree) -> void:
	var source := GubbinsScriptedRewriteSource.new()
	source.serving = false
	source.install()
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	view.select_finding(view.get_shown_findings()[0])
	checks.expect(source.get_watch_count(diagnosis) == 0 and source.get_ask_count() == 0,
			"a source that does not serve is asked nothing")
	checks.expect(not _row_part(view, 0, "Rewrite").visible and not view.get_node(REWRITE).visible,
			"and the view shows no advice")
	view.free()
	source.uninstall()


## With Guide off (or Diagnose, which it needs), a view in the tree and shown makes nothing and holds nothing.
func _check_switched_off(checks: Checks, tree: SceneTree) -> void:
	var diagnosis := GubbinsDiagnosis.new()
	var view := GubbinsFindingsView.new()
	view.diagnosis = diagnosis
	tree.root.add_child(view)
	await Checks.frames(tree, 2)
	checks.expect(not view.is_active(), "a view does not work while Guide is off")
	checks.expect_eq(view.get_child_count(true), 0, "a view makes no control while Guide is off")
	checks.expect(not diagnosis.is_held() and diagnosis.finding_raised.get_connections().is_empty(),
			"a view holds and listens to nothing while Guide is off")
	checks.expect(view.get_preview() == null, "a view makes no preview while Guide is off")
	checks.expect_eq(view.get_refresh_count(), 0, "a view refreshes nothing while Guide is off")
	view.free()



## The list takes its rows' height and the guidance the rest, so no empty area sits between them.
func _check_layout(checks: Checks, tree: SceneTree) -> void:
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	await Checks.frames(tree, 3)
	var split := view.get_node("Content/Split") as SplitContainer
	var pane := view.get_node("Content/Split/List") as Control
	var rows := view.get_node(ROWS) as Control
	var guidance := view.get_node("Content/Split/Guidance") as Control
	checks.expect(pane.size.y <= rows.get_combined_minimum_size().y + 1.0,
			"a short list is as tall as its rows (%s for %s)" % [pane.size.y, rows.get_combined_minimum_size().y])
	checks.expect(guidance.size.y >= split.size.y - pane.size.y - 32.0,
			"and the guidance takes the rest (%s of %s)" % [guidance.size.y, split.size.y])
	var many := diagnosis.rules.duplicate()
	for index in 40:
		many.append(_rule("TEST-MANY-%03d" % index, "gpu > 1", "gpu - 1", &""))
	diagnosis.rules = many
	_evaluate(diagnosis)
	await Checks.frames(tree, 3)
	checks.expect(pane.size.y <= split.size.y * 0.5 + 1.0 and guidance.size.y >= split.size.y * 0.4,
			"a long list scrolls within half the view, and leaves the guidance the rest (%s, %s of %s)" %
			[pane.size.y, guidance.size.y, split.size.y])
	view.free()


## How many tweens of the tree still run (a killed or finished one stays listed until the next frame drops it).
static func _running_tweens(tree: SceneTree) -> int:
	var count := 0
	for tween: Tween in tree.get_processed_tweens():
		if tween.is_valid() and tween.is_running():
			count += 1
	return count


func _check_motion(checks: Checks, tree: SceneTree) -> void:
	var host := GubbinsHost.get_installed()
	var before: int = host.motion
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	_evaluate(diagnosis, {"gpu": 15.0})
	await Checks.frames(tree, 2)

	host.motion = GubbinsHost.MOTION_FULL
	var box := _row_part(view, 0, "Select").get_parent() as Control
	var hover := _row_part(view, 0, "Hover")
	box.mouse_entered.emit()
	checks.expect(hover.modulate.a < 1.0 and _running_tweens(tree) > 0,
			"a hover eases in on a tween (%s)" % hover.modulate.a)
	await tree.create_timer(PAST_MOTION).timeout
	checks.expect(is_equal_approx(hover.modulate.a, 1.0), "and ends shown (%s)" % hover.modulate.a)
	checks.expect(_running_tweens(tree) == 0, "and leaves no tween running once it ends")

	host.motion = GubbinsHost.MOTION_REDUCED
	box.mouse_exited.emit()
	checks.expect(is_equal_approx(hover.modulate.a, 0.0) and _running_tweens(tree) == 0,
			"with reduced motion a hover goes at once (%s)" % hover.modulate.a)

	host.motion = GubbinsHost.MOTION_FULL
	# A new finding's row opens: from no height to its own, while the rows below make room.
	_evaluate(diagnosis, {"process.mean": 9.0})
	var opened := -1
	for index in view.get_shown_findings().size():
		if view.get_shown_findings()[index].get_rule_id() == "TEST-SCRIPT-001":
			opened = index
	var slot := view.get_node("%s/Row%d" % [ROWS, opened]) as Control
	var full := (slot.get_node("Box") as Control).get_combined_minimum_size().y
	checks.expect(slot.custom_minimum_size.y < full and slot.modulate.a < 1.0,
			"a new finding's row eases open (%s of %s)" % [slot.custom_minimum_size.y, full])
	await tree.create_timer(PAST_MOTION).timeout
	full = (slot.get_node("Box") as Control).get_combined_minimum_size().y
	checks.expect(is_equal_approx(slot.custom_minimum_size.y, full) and is_equal_approx(slot.modulate.a, 1.0),
			"and ends at its full height (%s of %s)" % [slot.custom_minimum_size.y, full])

	# A selection eases in; one that follows within 150 ms (a key held down) changes at once.
	(_row_part(view, 0, "Select") as Button).pressed.emit()
	var first := _row_part(view, 0, "Selected")
	checks.expect(first.modulate.a < 1.0, "a selection eases in (%s)" % first.modulate.a)
	(_row_part(view, 1, "Select") as Button).pressed.emit()
	var second := _row_part(view, 1, "Selected")
	checks.expect(is_equal_approx(second.modulate.a, 1.0) and is_equal_approx(first.modulate.a, 0.0),
			"a selection repeated within 150 ms changes at once (%s, %s)" % [second.modulate.a, first.modulate.a])

	# Hidden part way through a change, the view shows it at its end and runs nothing.
	await tree.create_timer(PAST_MOTION).timeout
	box.mouse_entered.emit()
	view.hide()
	checks.expect(is_equal_approx(hover.modulate.a, 0.0) and _running_tweens(tree) == 0,
			"a hidden view ends its motion at once and runs no tween (%s)" % hover.modulate.a)
	view.show()
	host.motion = before
	view.free()
