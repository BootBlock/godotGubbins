## Asks the engine's analyser for the types in copies of scripts, in a process of its own that the advisor starts while
## `gubbins/advisor/read_types` is on. Started with `--check-only`, the engine quits before it makes the autoloads.
##
## `-- --gubbins-read-types=<file>` names the questions: `[{"path": "res://a.gd", "copy": "<source>"}]`. The answers go
## to `<file>.answers`: for each copy in its order, the errors of its analysis that are about the advisor's variables.
## Each copy holds a line that does not fit its type, so the engine never compiles or runs one.
extends MainLoop

const OPTION := "--gubbins-read-types="
const ANSWERS := ".answers"
const VARIABLE := "\"__gubbins_"


class Listener extends Logger:
	var heard: PackedStringArray = []

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool,
			_error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		var said := code if rationale.is_empty() else rationale
		if said.contains(VARIABLE):
			heard.append(said)


static func _static_init() -> void:
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with(OPTION):
			_answer(argument.trim_prefix(OPTION))


static func _answer(path: String) -> void:
	var questions: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
	if questions is not Array:
		return
	var listener := Listener.new()
	OS.add_logger(listener)
	var answers: Array[PackedStringArray] = []
	for question: Dictionary in questions:
		listener.heard = PackedStringArray()
		var copy := GDScript.new()
		copy.take_over_path(question["path"])
		copy.source_code = question["copy"]
		copy.reload()
		answers.append(listener.heard)
	OS.remove_logger(listener)
	var file := FileAccess.open(path + ANSWERS, FileAccess.WRITE)
	if file != null:
		file.store_string(JSON.stringify(answers))
