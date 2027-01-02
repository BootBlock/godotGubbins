## The time limit of a game that a check starts. The regression it catches: a game that goes on after its limit, which the
## tools name but must not end from outside.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const TimeLimit := preload("res://tests/time_limit.gd")
const ENDLESS := "res://tests/endless.gd"
const LIMIT_S := 5.0
const LONGEST_S := 30.0


func run(checks: Checks, tree: SceneTree) -> void:
	# It goes at the end of the first frame.
	await Checks.frames(tree, 2)
	checks.expect(not tree.root.has_node("TimeLimit"), "no check sees a node for the limit")
	# This run can have a limit of its own.
	var own := OS.get_environment(TimeLimit.VARIABLE)
	var began := Time.get_unix_time_from_system()
	OS.set_environment(TimeLimit.VARIABLE, str(began + LIMIT_S - TimeLimit.WITHOUT_WINDOW_MORE_S))
	var process := GubbinsChildEngine.start(ProjectSettings.globalize_path("res://"), ENDLESS)
	if own.is_empty():
		OS.unset_environment(TimeLimit.VARIABLE)
	else:
		OS.set_environment(TimeLimit.VARIABLE, own)
	checks.expect(await Checks.child_ended(tree, process, LONGEST_S), "a game ends itself at its time limit")
	checks.expect(Time.get_unix_time_from_system() - began >= LIMIT_S, "one without a window later than one that draws, which it can have started")
	checks.expect_eq(OS.get_process_exit_code(process), TimeLimit.EXIT_CODE, "its exit code names the limit")
