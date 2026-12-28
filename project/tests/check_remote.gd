## The link for agents, as a game that nobody opened it for sees it. The regressions each check catches: the class or a
## method not registered; a link that is open though nobody asked, or that a script can open; and the switched-off module,
## which must stay closed although the environment asks for a link. What an open link does is checked from outside the
## game, by tools/remote_check.py.
## Run with `-- --remote-off`, `gubbins/modules/remote/enabled=false` in override.cfg and GUBBINS_PITWALL=1 in the
## environment to check the switched-off module instead.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const METHODS := ["is_open", "get_session_id", "has_log_listener"]


func run(checks: Checks, _tree: SceneTree) -> void:
	var is_off := OS.get_cmdline_user_args().has("--remote-off")
	checks.expect_eq(GubbinsModules.is_enabled("remote"), not is_off, "the module runs unless it is switched off")
	if is_off:
		checks.expect_eq(OS.get_environment("GUBBINS_PITWALL"), "1", "the environment asks for a link")
	checks.expect(ClassDB.class_exists("GubbinsRemote"), "GubbinsRemote is registered")
	var methods: Array[String] = []
	for method in ClassDB.class_get_method_list("GubbinsRemote", true):
		methods.append(method["name"])
	methods.sort()
	var expected := METHODS.duplicate()
	expected.sort()
	checks.expect_eq(methods, expected, "a script can only ask, and has no method that opens a link")
	checks.expect(not GubbinsRemote.is_open(), "no link is open")
	checks.expect_eq(GubbinsRemote.get_session_id(), "", "and the game has no name for an agent")
