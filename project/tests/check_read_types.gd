## The process that reads types for the advisor: the engine's words for each type, and that no autoload's code runs in
## it. It runs on a small project of its own, with an autoload whose `_static_init` leaves a mark.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const DRIVER := "res://addons/gubbins/advisor/read_types.gd"
const PROJECT := "user://read_types_check"
const MARK := "MARK autoload static"
## The longest that the engine may take to answer: the advisor's own limit.
const LIMIT_SECONDS := 120
const LOUD := "extends Node\nvar number: int = 3\nstatic func _static_init() -> void:\n\tprint(\"%s\")\n" % MARK
const HERO := "extends Node3D\nvar points: PackedVector3Array\nfunc work(any) -> void:\n%s\tprint(points, any, Loud.number)\n"
## A copy that loads the autoload's script, and so runs its `_static_init` once it compiles.
const PRELOADER := "extends Node\nconst LOUD := preload(\"res://loud.gd\")\n"
## Each operand, and the type that the engine must give it: none for one with no sure type.
const OPERANDS := {
	"Loud.number": "int",
	"position": "Vector3",
	"points": "PackedVector3Array",
	"points[0].x": "float",
	"any": "",
}


func run(checks: Checks, tree: SceneTree) -> void:
	_write("project.godot", "config_version=5\n[application]\nconfig/name=\"read types\"\n[autoload]\nLoud=\"*res://loud.gd\"\n")
	_write("loud.gd", LOUD)
	_write("read_types.gd", FileAccess.get_file_as_string(DRIVER))
	var names := OPERANDS.keys()
	var lines := ""
	for index in names.size():
		lines += "\tvar __gubbins_%d: AABB = (%s)\n" % [index + 1, names[index]]
	_write("hero.gd", HERO % "")
	var known := "\tvar __gubbins_0: AABB = (1)\n"

	var said := await _ask(tree, [HERO % (known + lines), HERO % known])
	var answers: Variant = JSON.parse_string(FileAccess.get_file_as_string(PROJECT.path_join("ask.json.answers")))
	checks.expect(answers is Array and answers.size() == 2, "each copy has its answer: %s" % said)
	if answers is Array and answers.size() == 2:
		checks.expect(_says(answers[0], 0, "int"), "the known value has its type")
		for index in names.size():
			var type: String = OPERANDS[names[index]]
			if type.is_empty():
				checks.expect(not "\n".join(answers[0]).contains("__gubbins_%d\"" % (index + 1)),
						"%s has no sure type, so no answer" % names[index])
			else:
				checks.expect(_says(answers[0], index + 1, type), "%s is of the type %s" % [names[index], type])
		checks.expect("\n".join(answers[1]).count("specified type") == 1, "a copy's answers are its own")
	checks.expect(not said.contains(MARK), "no _static_init of an autoload that a copy names runs")
	# A copy that preloads the autoload's script would run it, and the line that must fail is what stops that: the same
	# copy without the line runs it.
	said = await _ask(tree, [PRELOADER + "func work() -> void:\n" + known])
	checks.expect(not said.contains(MARK) and said.contains("Cannot assign a value of type"),
			"no _static_init of an autoload runs for a copy that cannot compile: %s" % said)
	said = await _ask(tree, [PRELOADER])
	checks.expect(said.contains(MARK), "the check can hear the autoload's _static_init: %s" % said)

	for file in ["project.godot", "loud.gd", "read_types.gd", "hero.gd", "ask.json", "ask.json.answers", "ask.log"]:
		DirAccess.remove_absolute(PROJECT.path_join(file))


## Asks the engine about `copies` of the hero in a process of its own, and gives what it logged.
func _ask(tree: SceneTree, copies: Array) -> String:
	var questions := []
	for copy: String in copies:
		questions.append({"path": "res://hero.gd", "copy": copy})
	_write("ask.json", JSON.stringify(questions))
	var folder := ProjectSettings.globalize_path(PROJECT)
	var log_file := folder.path_join("ask.log")
	var process := GubbinsChildEngine.start(folder, "res://read_types.gd",
			["--gubbins-read-types=" + folder.path_join("ask.json")], ["--log-file", log_file, "--check-only"])
	if not await Checks.child_ended(tree, process, LIMIT_SECONDS):
		return "the engine did not end in %d seconds" % LIMIT_SECONDS
	return FileAccess.get_file_as_string(log_file)


func _says(answers: Array, number: int, type: String) -> bool:
	return "\n".join(answers).contains("Cannot assign a value of type %s to variable \"__gubbins_%d\"" % [type, number])


func _write(file: String, text: String) -> void:
	DirAccess.make_dir_recursive_absolute(PROJECT)
	FileAccess.open(PROJECT.path_join(file), FileAccess.WRITE).store_string(text)
