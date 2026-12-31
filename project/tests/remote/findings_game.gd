## A game with more processing nodes than its budget (CPU-NODES-001), for the checks of Pitwall's tool `performance`. It
## prints the text of the button and of the script for each finding that ended, so that the link's text can be compared.
##
## --cycles=<n>: the nodes come and go so many times (default 1), and then stay away. 0: they stay.
## --rewrite: the budget of the process step is so small that its rule finds the slow script of `res://advisor/script_fix`.
## The game then prints the rewrite text of the button and of the script as soon as the advice is ready.
## --view: a findings view is open from the start. --view-hides=<s>: it hides after so many seconds.
extends Node

const Ticker := preload("res://diagnose/ticker.gd")
const NODES := 1100
## The rule raises after 3 s and ends after 3 s, each in windows of 1 s.
const PHASE_S := 5.0
const SLOW_SCENE := "res://advisor/script_fix/script_fix.tscn"
const SMALL_BUDGET_MS := 0.05

var is_held: bool:
	get:
		return GubbinsDiagnosis.get_shared().is_held()
var is_view_active: bool:
	get:
		return _view != null and _view.is_active()

var _view: GubbinsFindingsView = null
var _copies: GubbinsFindingsView = null
var _crowd: Node = null


func _ready() -> void:
	ProjectSettings.set_setting("gubbins/prompt/preview", false)
	_copies = GubbinsFindingsView.new()
	_copies.hide()
	_copies.prompt_copied.connect(_on_copied)
	_copies.rewrite_prompt_copied.connect(_on_copied)
	add_child(_copies)
	if _has("--rewrite"):
		_find_slow_script()
		return
	GubbinsDiagnosis.get_shared().finding_resolved.connect(_on_resolved)
	if _has("--view") or _number("--view-hides", 0.0) > 0.0:
		_view = GubbinsFindingsView.new()
		add_child(_view)
	if _number("--view-hides", 0.0) > 0.0:
		get_tree().create_timer(_number("--view-hides", 0.0)).timeout.connect(_view.hide)
	_run_cycles(int(_number("--cycles", 1.0)))


func _find_slow_script() -> void:
	var budgets: GubbinsBudget = GubbinsHost.get_installed().budgets.duplicate(true)
	budgets.tiers[&"default"][&"process_ms"] = SMALL_BUDGET_MS
	GubbinsHost.get_installed().budgets = budgets
	GubbinsAdvisor.get_shared().advice_changed.connect(_on_advice)
	add_child((load(SLOW_SCENE) as PackedScene).instantiate())


func _on_advice(finding: GubbinsFinding) -> void:
	if GubbinsAdvisor.get_shared().get_state(finding) != GubbinsAdvisor.STATE_READY:
		return
	print("SCRIPT #%d %s" % [finding.get_number(), JSON.stringify(GubbinsPrompt.of_rewrite(finding).get_text())])
	_copies.copy_rewrite_prompt(finding)


func _run_cycles(cycles: int) -> void:
	_set_crowd(true)
	for _cycle in cycles:
		await get_tree().create_timer(PHASE_S).timeout
		_set_crowd(false)
		await get_tree().create_timer(PHASE_S).timeout
		if _cycle + 1 < cycles:
			_set_crowd(true)
	print("cycles done")


func _set_crowd(is_there: bool) -> void:
	if not is_there:
		_crowd.queue_free()
		return
	_crowd = Node.new()
	for _index in NODES:
		_crowd.add_child(Ticker.new())
	add_child(_crowd)


func _on_resolved(finding: GubbinsFinding) -> void:
	print("SCRIPT #%d %s" % [finding.get_number(), JSON.stringify(GubbinsPrompt.of_finding(finding).get_text())])
	_copies.copy_prompt(finding)


func _on_copied(finding: GubbinsFinding, text: String, _to_clipboard: bool, _previewed: bool) -> void:
	print("BUTTON #%d %s" % [finding.get_number(), JSON.stringify(text)])


func _has(argument: String) -> bool:
	return OS.get_cmdline_user_args().has(argument)


func _number(argument: String, default: float) -> float:
	for given in OS.get_cmdline_user_args():
		if given.begins_with(argument + "="):
			return float(given.trim_prefix(argument + "="))
	return default
