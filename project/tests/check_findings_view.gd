## The findings view and the prompt preview, driven through their own controls' signals on a scripted diagnosis. The
## regressions each check catches: rows that do not follow a raise, a resolve, a verify or a change of cost, or that
## are not ordered standing, resolved, verified and costliest first (no cost last); a rule raised again that takes a
## second row; a pool that makes new rows for findings it already had rows for; a view that works while hidden (holds
## its diagnosis, listens to it, processes frames or refreshes); a view shown again that misses what was raised while
## it was hidden; guidance shown that is not the selected finding's (its meaning, its links, its verify clause), or a
## rule with no guidance shown as if it had one; a preview whose copied text is not the text it shows, whose size,
## token or redaction counts or cut are not the builder's, whose cap is not the one the prompt was built to, or that
## is skipped while `gubbins/prompt/preview` is on;
## a copy with the preview off that does not happen at once or does not say so; an evidence export whose file the
## prompt does not then name; rewrite advice (from a scripted source) whose action shows before it is ready or stays
## after it is not, whose detail is another finding's, out of order or left stale, that is asked for again when nothing
## changed, or that is never asked for again after it changed while the view was hidden; a rewrite prompt that is built
## by another builder or from another guidebook, or whose copied text is not the text shown; a source watched while the
## view is hidden, or not let go of; and, with Guide off, a view that makes or holds anything.
## Run with `-- --guide-off` or `-- --diagnose-off` (and the module switched off in override.cfg) to check the
## switched-off view instead.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const CheckGuide := preload("res://tests/check_guide.gd")
const SECOND := 1_000_000
const PREVIEW_SETTING := "gubbins/prompt/preview"
const EVIDENCE_FOLDER := "user://gubbins/evidence"
## The figures of a quiet game: no rule below is raised on them.
const CLEAN := {"gpu": 5.0, "budget.gpu_ms": 10.0, "process.mean": 2.0, "budget.process_ms": 4.0,
		"physics.mean": 1.0, "budget.physics_ms": 3.0}
const ROWS := "Content/Split/List/Rows"

## The scripted diagnosis's own clock, ahead of the real one so its windows never run backwards.
var _now := 0


func run(checks: Checks, tree: SceneTree) -> void:
	var args := OS.get_cmdline_user_args()
	if args.has("--guide-off") or args.has("--diagnose-off"):
		await _check_switched_off(checks, tree)
		return
	_now = Time.get_ticks_usec()
	await _check_rows(checks, tree)
	await _check_hidden(checks, tree)
	await _check_guidance(checks, tree)
	await _check_preview(checks, tree)
	await _check_preview_off(checks, tree)
	await _check_export(checks, tree)
	_check_rewrite_advice(checks, tree)
	await _check_rewrite_prompt(checks, tree)
	_check_no_rewrite_source(checks, tree)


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


static func _row_part(view: GubbinsFindingsView, row: int, part: String) -> Control:
	return view.get_node("%s/Row%d/Line/%s" % [ROWS, row, part]) as Control


func _check_rows(checks: Checks, tree: SceneTree) -> void:
	var guidebook := _guidebook()
	var diagnosis := _diagnosis(guidebook)
	var view := _shown_view(tree, diagnosis, guidebook)
	checks.expect(view.is_active() and diagnosis.is_held(), "a shown view holds its diagnosis")
	checks.expect(view.get_shown_findings().is_empty() and view.get_pool_size() == 0, "no finding, no row")

	_evaluate(diagnosis, {"gpu": 15.0, "process.mean": 5.0})
	checks.expect_eq(_ids(view), PackedStringArray(["TEST-GPU-001", "TEST-SCRIPT-001"]),
			"raised findings are listed costliest first")
	checks.expect_eq((_row_part(view, 0, "Select") as Button).text, "Title of TEST-GPU-001", "a row shows its title")
	checks.expect_eq((_row_part(view, 0, "Cost") as Label).text, "5.00 ms", "a row shows its cost")
	checks.expect_eq((_row_part(view, 0, "State") as Label).text, "standing", "a raised finding stands")
	var first_row := _row_part(view, 0, "Select").get_instance_id()

	_evaluate(diagnosis, {"process.mean": 14.0})
	checks.expect_eq(_ids(view), PackedStringArray(["TEST-SCRIPT-001", "TEST-GPU-001"]),
			"a change of cost re-ranks the rows")
	checks.expect_eq((_row_part(view, 0, "Cost") as Label).text, "10.00 ms", "a row's cost follows the diagnosis")

	_evaluate(diagnosis, {"physics.mean": 9.0})
	checks.expect_eq(_ids(view), PackedStringArray(["TEST-SCRIPT-001", "TEST-GPU-001", "TEST-PHYS-001"]),
			"a finding with no cost ranks last")
	checks.expect_eq((_row_part(view, 2, "Cost") as Label).text, "---", "a finding with no cost shows none")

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
			diagnosis.costs_changed.get_connections().is_empty(), "a hidden view listens to nothing")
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
	checks.expect(view.get_node(body + "Text4").text.ends_with("gpu <= budget.gpu_ms * 0.9 for 2s"),
			"its verify clause is shown")
	checks.expect(view.get_node(body + "Text3").text.contains("Fix test.gpu. Trade-off: It costs a little."),
			"its fixes are shown with their trade-offs")
	checks.expect((_row_part(view, 0, "Select") as Button).button_pressed and
			not (_row_part(view, 1, "Select") as Button).button_pressed, "the selected row is shown pressed")

	(_row_part(view, 1, "Select") as Button).pressed.emit()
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
	var text := view.get_node("%s/Text%d" % [REWRITE, list]) as Label
	return text.text if text.visible and (view.get_node("%s/Heading%d" % [REWRITE, list]) as Label).visible else ""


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

	source.set_advice(gpu, GubbinsScriptedRewriteSource.STATE_READY, _ready_advice())
	checks.expect(gpu_action.visible and not script_action.visible,
			"Copy rewrite prompt is on the row whose advice is ready, and on no other")
	checks.expect_eq(summary.text, "Recommended: C++ in a GDExtension.\nStrength: strong\nHot path: swarm.step\n" +
			"Expected gain: Not yet measured.", "the detail starts with what is recommended")
	checks.expect_eq(_advice_list(view, 0), "1. Skip what is out of view.\n2. Work out the angle from the time.\n",
			"then the steps before it, in their order")
	checks.expect_eq(_advice_list(view, 1), "- C++: it ranks after the GPU.\n", "then why the others were not chosen")
	checks.expect_eq(_advice_list(view, 2), "- The scope swarm.step.\n- The script's source.\n",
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

