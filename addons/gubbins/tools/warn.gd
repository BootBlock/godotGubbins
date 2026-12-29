## Warns in the output when a rule of the game itself finds a problem while the game runs, such as code that takes too long.
##
## Add it as an autoload: Warn="*res://addons/gubbins/tools/warn.gd". It judges the rules in the folders of the Project Setting
## gubbins/rules/packs. In a release build it does nothing. While it judges, it holds the figures that the rules read.
extends Node

## The text of a warning, for a test that waits for one.
signal warned(text: String)

const CORE_RULES := "res://addons/gubbins/rules/core/"

var _diagnosis: GubbinsDiagnosis


func _ready() -> void:
	if not OS.is_debug_build():
		return
	_diagnosis = GubbinsDiagnosis.new()
	_diagnosis.finding_raised.connect(_warn)
	_diagnosis.acquire()
	for problem in _diagnosis.get_problems():
		push_warning("A rule was left out: ", problem)


func _exit_tree() -> void:
	if _diagnosis != null:
		_diagnosis.release()
		_diagnosis = null


func _warn(finding: GubbinsFinding) -> void:
	if finding.get_rule().resource_path.begins_with(CORE_RULES):
		return
	var text := "%s: %s. Limit: %s." % [finding.get_rule_id(), finding.get_rule().title, finding.get_rule().trigger]
	var evidence := finding.get_evidence()
	for figure: String in evidence:
		text += " %s = %s." % [figure, _with_unit(figure, evidence[figure])]
	push_warning(text)
	warned.emit(text)


func _with_unit(figure: String, value: float) -> String:
	if figure.begins_with("scope.") and figure.ends_with(".calls") and not is_nan(value):
		return "%.2f calls a frame, over all frames" % value
	return GubbinsFigures.write_value(figure, value)
