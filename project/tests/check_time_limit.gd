## The time limit of a game that a check starts. The regression it catches: a game that goes on after its limit, which the
## tools name but must not end from outside.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const TimeLimit := preload("res://tests/time_limit.gd")
const ENDLESS := "res://tests/endless.gd"
const LIMIT_S := 1.0
const LONGEST_S := 30.0


func run(checks: Checks, tree: SceneTree) -> void:
	# It goes at the end of the first frame.
	await Checks.frames(tree, 2)
	checks.expect(not tree.root.has_node("TimeLimit"), "a game without a limit has no node for it")
	OS.set_environment(TimeLimit.VARIABLE, str(Time.get_unix_time_from_system() + LIMIT_S))
	var process := GubbinsChildEngine.start(ProjectSettings.globalize_path("res://"), ENDLESS)
	OS.unset_environment(TimeLimit.VARIABLE)
	checks.expect(await Checks.child_ended(tree, process, LONGEST_S), "a game ends itself at its time limit")
	checks.expect_eq(OS.get_process_exit_code(process), TimeLimit.EXIT_CODE, "its exit code names the limit")
