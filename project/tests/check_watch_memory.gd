## The command watch_memory.gd on small games, each in a process of its own, all at the same time. The regressions it catches:
## growth that the counts of the engine do not show; a list deep in a dictionary that nobody finds; a run without an end on lists that hold each other;
## a cache that fills once called a leak; one of many busy lists called a leak by chance; and a game that ends itself, told as level.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const TOOL := "res://addons/gubbins/tools/watch_memory.gd"
const FOLDER := "user://gubbins/checks/watch_memory"
const LONGEST_S := 60.0
## The exit code of each game, the texts that its answer has, and those that it must not have.
const GAMES := {
	"level": [0, ["verdict: level"], ["GROWS", "A cache"]],
	"leaks": [1, ["lost nodes of Node2D: ", "memory_game.gd._log: ", "MiB a minute", "verdict: GROWS", "60 s of the game showed. A cache that still fills"], ["_busy"]],
	"cache_once": [0, ["verdict: level"], ["GROWS", "A cache"]],
	"hidden_list": [1, ["(/root/HiddenList._of_a_part[part][events])", "verdict: GROWS"], ["lost nodes of"]],
	"leaves": [3, ["the game ended itself before 60 s were over"], ["verdict"]],
}


func run(checks: Checks, tree: SceneTree) -> void:
	DirAccess.make_dir_recursive_absolute(FOLDER)
	var processes := {}
	for game: String in GAMES:
		processes[game] = OS.create_process(OS.get_executable_path(), ["--headless", "--fixed-fps", "60", "--log-file", _log_of(game),
				"--path", ProjectSettings.globalize_path("res://"), "--script", TOOL, "--", "res://tests/memory/%s.tscn" % game, "60"])
	for game: String in GAMES:
		var wanted: Array = GAMES[game]
		if not await Checks.child_ended(tree, processes[game], LONGEST_S):
			checks.fail("the game %s did not end" % game)
			continue
		var text := FileAccess.get_file_as_string(_log_of(game))
		checks.expect_eq(OS.get_process_exit_code(processes[game]), wanted[0], "the exit code of the game %s" % game)
		for part: String in wanted[1]:
			checks.expect(text.contains(part), "the answer for %s has \"%s\" (%s)" % [game, part, text])
		for part: String in wanted[2]:
			checks.expect(not text.contains(part), "the answer for %s does not have \"%s\" (%s)" % [game, part, text])
		DirAccess.remove_absolute(_log_of(game))


static func _log_of(game: String) -> String:
	return ProjectSettings.globalize_path(FOLDER.path_join(game + ".log"))
