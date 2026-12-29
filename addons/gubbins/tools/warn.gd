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
	if is_nan(value):
		return "not measured"
	if figure.begins_with("slope(") and figure.find(")") == figure.length() - 1:
		return _with_unit(figure.trim_prefix("slope(").get_slice(",", 0).strip_edges(), value) + " a second"
	if figure.begins_with("scope.") and figure.ends_with(".calls"):
		return "%.2f calls a frame, over all frames" % value
	match GubbinsFigures.describe(figure).get("unit", GubbinsRowSpec.UNIT_NONE):
		GubbinsRowSpec.UNIT_MILLISECONDS:
			return "%.2f ms" % value
		GubbinsRowSpec.UNIT_BYTES:
			return String.humanize_size(int(value))
		GubbinsRowSpec.UNIT_PERCENT:
			return "%.1f %%" % value
		GubbinsRowSpec.UNIT_FRAMES_PER_SECOND:
			return "%.1f frames a second" % value
	return "%.2f" % value
